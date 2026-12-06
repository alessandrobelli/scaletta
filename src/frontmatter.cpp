#include "frontmatter.h"

#include <QRegularExpression>

#include <algorithm>

namespace Frontmatter {

namespace {
// The text cut into lines, each keeping its line ending, so joining them
// gives the text back.
QStringList splitLines(const QString &text) {
    QStringList lines;
    qsizetype start = 0;
    while (start < text.size()) {
        qsizetype end = text.indexOf(QLatin1Char('\n'), start);
        end = end < 0 ? text.size() : end + 1;
        lines.append(text.mid(start, end - start));
        start = end;
    }
    return lines;
}

QString withoutLineEnding(const QString &line) {
    qsizetype size = line.size();
    if (size > 0 && line.at(size - 1) == QLatin1Char('\n'))
        --size;
    if (size > 0 && line.at(size - 1) == QLatin1Char('\r'))
        --size;
    return line.left(size);
}

// Only plain spaces and tabs count as blank here, never QChar::isSpace():
// the project also runs split() over a file's raw bytes, where a byte such
// as 0xA0 is part of a letter and not a space.
bool isBlank(QChar c) {
    return c == QLatin1Char(' ') || c == QLatin1Char('\t');
}

bool isDelimiter(const QString &line, bool closing) {
    QString content = withoutLineEnding(line);
    while (!content.isEmpty() && isBlank(content.back()))
        content.chop(1);
    return content == QLatin1String("---") || (closing && content == QLatin1String("..."));
}

// Where the value starts on a line that sets `key`, or -1 when the line
// does not. The key may be quoted and may have spaces before its colon:
// other tools write both, and a key not recognised here would be set a
// second time below.
qsizetype valueStart(const QString &line, const QString &key) {
    if (key.isEmpty())
        return -1;
    const QString content = withoutLineEnding(line);
    const QStringList forms{key, QLatin1Char('"') + key + QLatin1Char('"'),
                            QLatin1Char('\'') + key + QLatin1Char('\'')};
    for (const QString &form : forms) {
        if (!content.startsWith(form))
            continue;
        qsizetype at = form.size();
        while (at < content.size() && isBlank(content.at(at)))
            ++at;
        if (at >= content.size() || content.at(at) != QLatin1Char(':'))
            continue;
        // "key:value" is one plain word in YAML, not a key.
        if (at + 1 == content.size() || isBlank(content.at(at + 1)))
            return at + 1;
    }
    return -1;
}

bool isKeyLine(const QString &line, const QString &key) {
    return valueStart(line, key) >= 0;
}

// A line that continues the key above it: indented, or a list item written
// at the key's own column, which YAML allows.
bool isOwnLine(const QString &content) {
    if (content.isEmpty())
        return false;
    return isBlank(content.at(0)) || content == QLatin1String("-")
           || content.startsWith(QLatin1String("- "));
}

bool isEmptyLine(const QString &line) {
    return withoutLineEnding(line).trimmed().isEmpty();
}

struct Span {
    int first = -1;
    int end = -1;
};

// The lines of a key: [first, end). Blank lines belong to it only when more
// of its lines follow, so the gap before the next key is not swallowed.
Span findKey(const QStringList &lines, const QString &key) {
    for (int i = 0; i < lines.size(); ++i) {
        if (!isKeyLine(lines.at(i), key))
            continue;
        Span span{i, i + 1};
        int next = i + 1;
        while (next < lines.size()) {
            int probe = next;
            while (probe < lines.size() && isEmptyLine(lines.at(probe)))
                ++probe;
            if (probe == lines.size() || !isOwnLine(withoutLineEnding(lines.at(probe))))
                break;
            next = probe + 1;
            span.end = next;
        }
        return span;
    }
    return {};
}

struct Scalar {
    QString text;
    bool quoted = false;
};

// One value starting at `position`, which is left on the `,` or `]` that
// ends it inside a flow list, and at the end of the text otherwise.
Scalar readScalar(const QString &text, qsizetype &position, bool flow) {
    while (position < text.size() && text.at(position).isSpace())
        ++position;
    Scalar scalar;
    if (position < text.size()
        && (text.at(position) == QLatin1Char('"') || text.at(position) == QLatin1Char('\''))) {
        const QChar quote = text.at(position++);
        scalar.quoted = true;
        while (position < text.size()) {
            const QChar c = text.at(position++);
            if (quote == QLatin1Char('"') && c == QLatin1Char('\\') && position < text.size()) {
                const QChar escaped = text.at(position++);
                // \xNN, \uNNNN and \UNNNNNNNN name a character by its number.
                const int digits = escaped == QLatin1Char('x') ? 2 : escaped == QLatin1Char('u') ? 4
                                   : escaped == QLatin1Char('U') ? 8 : 0;
                bool numbered = false;
                if (digits > 0 && position + digits <= text.size()) {
                    const char32_t code = text.mid(position, digits).toUInt(&numbered, 16);
                    if (numbered) {
                        scalar.text += QString::fromUcs4(&code, 1);
                        position += digits;
                    }
                }
                if (numbered)
                    continue;
                switch (escaped.unicode()) {
                case 'n': scalar.text += QLatin1Char('\n'); break;
                case 't': scalar.text += QLatin1Char('\t'); break;
                case 'r': scalar.text += QLatin1Char('\r'); break;
                case '0': scalar.text += QChar(0); break;
                default: scalar.text += escaped; break;
                }
            } else if (c == quote) {
                // A doubled quote is how a single-quoted value holds one.
                if (quote == QLatin1Char('\'') && position < text.size()
                    && text.at(position) == quote) {
                    scalar.text += quote;
                    ++position;
                } else {
                    break;
                }
            } else {
                scalar.text += c;
            }
        }
        // Whatever follows the closing quote is a comment or stray text.
        while (position < text.size()
               && !(flow && (text.at(position) == QLatin1Char(',')
                             || text.at(position) == QLatin1Char(']'))))
            ++position;
        return scalar;
    }

    const qsizetype start = position;
    qsizetype end = -1;
    while (position < text.size()) {
        const QChar c = text.at(position);
        if (flow && (c == QLatin1Char(',') || c == QLatin1Char(']')))
            break;
        // A `#` starts a comment only at the start or after a space, so
        // "C#" and "a#b" stay whole.
        if (!flow && c == QLatin1Char('#')
            && (position == start || text.at(position - 1).isSpace())) {
            end = position;
            position = text.size();
            break;
        }
        ++position;
    }
    scalar.text = text.mid(start, (end < 0 ? position : end) - start).trimmed();
    return scalar;
}

bool isNull(const QString &plain) {
    return plain == QLatin1String("~") || plain.compare(QLatin1String("null"), Qt::CaseInsensitive) == 0;
}

int indentOf(const QString &content) {
    int indent = 0;
    while (indent < content.size() && isBlank(content.at(indent)))
        ++indent;
    return indent;
}

bool needsQuotes(const QString &value) {
    if (value.isEmpty() || value != value.trimmed())
        return true;
    if (value.contains(QLatin1String(": ")) || value.contains(QLatin1String(" #"))
        || value.endsWith(QLatin1Char(':')))
        return true;
    if (QStringLiteral("[]{}*&!|>'\"%@-#,?`").contains(value.at(0)))
        return true;
    for (const QChar c : value) {
        if (c.unicode() < 0x20)
            return true;
    }
    // Plain words and numbers that YAML reads as something other than text.
    static const QRegularExpression other(
        QStringLiteral("^(true|false|yes|no|on|off|null|~|[-+.]?[0-9][0-9_.,:eExXa-fA-F+-]*|"
                       "[-+]?\\.(inf|nan))$"),
        QRegularExpression::CaseInsensitiveOption);
    return other.match(value).hasMatch();
}

QString written(const QString &value) {
    if (!needsQuotes(value))
        return value;
    QString out = QStringLiteral("\"");
    for (const QChar c : value) {
        switch (c.unicode()) {
        case '\\': out += QLatin1String("\\\\"); break;
        case '"': out += QLatin1String("\\\""); break;
        case '\n': out += QLatin1String("\\n"); break;
        case '\t': out += QLatin1String("\\t"); break;
        case '\r': out += QLatin1String("\\r"); break;
        default: out += c; break;
        }
    }
    return out + QLatin1Char('"');
}

// Whether what follows a value on its line is nothing: a comment there, or
// stray text, is not carried over by a rewrite.
bool endsCleanly(const QString &text, qsizetype position) {
    for (qsizetype i = position; i < text.size(); ++i) {
        if (!isBlank(text.at(i)))
            return false;
    }
    return true;
}

// A value this reader takes in whole: quoted with nothing after it, or
// plain and neither a comment, a map entry, nor one of YAML's other forms
// (block text, a nested list or map, an anchor, a tag).
bool isPlainValue(const QString &value) {
    const QString text = value.trimmed();
    if (text.isEmpty())
        return true;
    if (text.at(0) == QLatin1Char('"') || text.at(0) == QLatin1Char('\'')) {
        const QChar quote = text.at(0);
        qsizetype at = 1;
        while (at < text.size()) {
            if (quote == QLatin1Char('"') && text.at(at) == QLatin1Char('\\')) {
                at += 2;
            } else if (text.at(at) == quote) {
                if (quote == QLatin1Char('\'') && at + 1 < text.size() && text.at(at + 1) == quote)
                    at += 2;
                else
                    return endsCleanly(text, at + 1);
            } else {
                ++at;
            }
        }
        return false; // Never closed: it runs on over the next lines.
    }
    if (QStringLiteral("[{|>&*!#").contains(text.at(0)))
        return false;
    return !text.contains(QLatin1String(" #")) && !text.contains(QLatin1String(": "))
           && !text.endsWith(QLatin1Char(':'));
}

// Whether the lines of a key are written in a form that can be replaced
// with a plain list and lose nothing: a single value, a one-line flow list
// of plain values, or a block list of them. Comments among them, items that
// are maps, lists inside lists and values running over several lines are
// the writer's own business, and a key holding any of those is left alone.
bool isReplaceable(const QStringList &lines, const Span &span, const QString &key) {
    const QString first = withoutLineEnding(lines.at(span.first));
    const QString rest = first.mid(valueStart(first, key)).trimmed();
    if (rest.startsWith(QLatin1Char('['))) {
        // A flow list, which may run over the indented lines below it. It
        // has to close on the last of them, hold no list or map of its own,
        // and no comment.
        QString flow = rest;
        for (int i = span.first + 1; i < span.end; ++i)
            flow += QLatin1Char(' ') + withoutLineEnding(lines.at(i)).trimmed();
        if (!flow.endsWith(QLatin1Char(']')))
            return false;
        QString item;
        QChar quote;
        for (qsizetype i = 1; i + 1 < flow.size(); ++i) {
            const QChar c = flow.at(i);
            if (!quote.isNull()) {
                if (quote == QLatin1Char('"') && c == QLatin1Char('\\') && i + 2 < flow.size()) {
                    item += c;
                    item += flow.at(++i);
                    continue;
                }
                if (c == quote)
                    quote = QChar();
            } else if ((c == QLatin1Char('"') || c == QLatin1Char('\'')) && item.trimmed().isEmpty()) {
                quote = c;
            } else if (c == QLatin1Char(',')) {
                if (!isPlainValue(item))
                    return false;
                item.clear();
                continue;
            } else if (QStringLiteral("[]{}").contains(c)) {
                return false;
            }
            item += c;
        }
        return quote.isNull() && isPlainValue(item);
    }
    if (!rest.isEmpty())
        return span.end == span.first + 1 && isPlainValue(rest);

    int indent = -1;
    for (int i = span.first + 1; i < span.end; ++i) {
        const QString content = withoutLineEnding(lines.at(i));
        if (content.trimmed().isEmpty())
            continue;
        const int lead = indentOf(content);
        const QString item = content.mid(lead);
        if (item != QLatin1String("-") && !item.startsWith(QLatin1String("- ")))
            return false;
        if (indent < 0)
            indent = lead;
        if (lead != indent || !isPlainValue(item.mid(1)))
            return false;
    }
    return true;
}

// How far a line opens or closes flow lists and maps, quotes left out.
int flowDepthChange(const QString &content) {
    int change = 0;
    QChar quote;
    for (qsizetype i = 0; i < content.size(); ++i) {
        const QChar c = content.at(i);
        if (!quote.isNull()) {
            if (quote == QLatin1Char('"') && c == QLatin1Char('\\'))
                ++i;
            else if (c == quote)
                quote = QChar();
        } else if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            // An apostrophe inside a word is a letter, not a quote.
            if (i == 0 || !content.at(i - 1).isLetterOrNumber())
                quote = c;
        } else if (c == QLatin1Char('[') || c == QLatin1Char('{')) {
            ++change;
        } else if (c == QLatin1Char(']') || c == QLatin1Char('}')) {
            --change;
        } else if (c == QLatin1Char('#') && (i == 0 || isBlank(content.at(i - 1)))) {
            break;
        }
    }
    return change;
}

// Whether the lines between two `---` read as fields. A note may open with
// a `---` rule and have another further down; the prose between them is
// not frontmatter, and taking it for some would hide it from the editor
// and write fields into it.
bool looksLikeFields(const QString &yaml) {
    const QStringList lines = splitLines(yaml);
    bool keyed = false;
    int depth = 0;
    for (const QString &line : lines) {
        const QString content = withoutLineEnding(line);
        if (content.trimmed().isEmpty())
            continue;
        if (depth > 0 || isBlank(content.at(0))) {
            // Inside a flow list or under a key: part of the value above,
            // which has to exist.
            if (!keyed)
                return false;
            depth = std::max(0, depth + flowDepthChange(content));
            continue;
        }
        if (content.at(0) == QLatin1Char('#'))
            continue;
        if (content == QLatin1String("-") || content.startsWith(QLatin1String("- "))) {
            // A list written at its key's own column.
            if (!keyed)
                return false;
            continue;
        }
        // A key: something, then a colon followed by a space or the end.
        qsizetype colon = -1;
        if (content.at(0) == QLatin1Char('"') || content.at(0) == QLatin1Char('\'')) {
            const qsizetype close = content.indexOf(content.at(0), 1);
            if (close < 0)
                return false;
            colon = close + 1;
            while (colon < content.size() && isBlank(content.at(colon)))
                ++colon;
            if (colon >= content.size() || content.at(colon) != QLatin1Char(':'))
                return false;
        } else {
            for (qsizetype i = 1; i < content.size(); ++i) {
                if (content.at(i) == QLatin1Char(':')
                    && (i + 1 == content.size() || isBlank(content.at(i + 1)))) {
                    colon = i;
                    break;
                }
            }
            if (colon < 0)
                return false;
        }
        keyed = true;
        depth = std::max(0, flowDepthChange(content.mid(colon + 1)));
    }
    return true;
}
} // namespace

Parts split(const QString &text) {
    Parts parts;
    parts.body = text;
    const qsizetype firstEnd = text.indexOf(QLatin1Char('\n'));
    if (firstEnd < 0 || !isDelimiter(text.left(firstEnd + 1), false))
        return parts;

    qsizetype start = firstEnd + 1;
    while (start < text.size()) {
        qsizetype end = text.indexOf(QLatin1Char('\n'), start);
        end = end < 0 ? text.size() : end + 1;
        const QString line = text.mid(start, end - start);
        if (isDelimiter(line, true)) {
            const QString yaml = text.mid(firstEnd + 1, start - firstEnd - 1);
            if (!looksLikeFields(yaml))
                return parts;
            parts.has = true;
            parts.open = text.left(firstEnd + 1);
            parts.yaml = yaml;
            parts.close = line;
            parts.body = text.mid(end);
            return parts;
        }
        start = end;
    }
    return parts;
}

QString join(const Parts &parts) {
    if (parts.has)
        return parts.open + parts.yaml + parts.close + parts.body;
    if (parts.yaml.isEmpty())
        return parts.body;
    QString text = QStringLiteral("---\n") + parts.yaml;
    if (!text.endsWith(QLatin1Char('\n')))
        text += QLatin1Char('\n');
    return text + QStringLiteral("---\n") + parts.body;
}

QStringList list(const QString &yaml, const QString &key) {
    const QStringList lines = splitLines(yaml);
    const Span span = findKey(lines, key);
    if (span.first < 0)
        return {};

    QStringList values;
    const QString keyLine = withoutLineEnding(lines.at(span.first));
    const QString rest = keyLine.mid(valueStart(keyLine, key));
    if (rest.trimmed().startsWith(QLatin1Char('['))) {
        // A flow list may run over the following lines.
        QString flow = rest.trimmed();
        for (int i = span.first + 1; i < span.end; ++i)
            flow += QLatin1Char(' ') + withoutLineEnding(lines.at(i)).trimmed();
        qsizetype position = 1;
        while (position < flow.size()) {
            const Scalar scalar = readScalar(flow, position, true);
            if (scalar.quoted || !scalar.text.isEmpty())
                values.append(scalar.text);
            if (position >= flow.size() || flow.at(position) == QLatin1Char(']'))
                break;
            ++position;
        }
        return values;
    }

    qsizetype position = 0;
    const Scalar single = readScalar(rest, position, false);
    if (single.quoted || !single.text.isEmpty()) {
        if (single.quoted || !isNull(single.text))
            values.append(single.text);
        return values;
    }

    // The items are the `- ` lines at the indentation of the first one;
    // anything deeper belongs to an item and is not a value of the list.
    int indent = -1;
    for (int i = span.first + 1; i < span.end; ++i) {
        const QString content = withoutLineEnding(lines.at(i));
        const int lead = indentOf(content);
        const QString item = content.mid(lead);
        if (item != QLatin1String("-") && !item.startsWith(QLatin1String("- "))) {
            // A nested map under the key, not a list.
            if (indent < 0 && !item.isEmpty() && !item.startsWith(QLatin1Char('#')))
                break;
            continue;
        }
        if (indent < 0)
            indent = lead;
        if (lead != indent)
            continue;
        position = 1;
        const Scalar scalar = readScalar(item, position, false);
        if (scalar.quoted || !scalar.text.isEmpty())
            values.append(scalar.text);
    }
    return values;
}

QString setList(const QString &yaml, const QString &key, const QStringList &values) {
    const QStringList lines = splitLines(yaml);
    const Span span = findKey(lines, key);
    if (key.isEmpty() || (span.first < 0 && values.isEmpty()))
        return yaml;
    // Written in a way a plain list cannot stand in for: not touched.
    if (span.first >= 0 && !isReplaceable(lines, span, key))
        return yaml;

    const QString ending = yaml.contains(QLatin1String("\r\n")) ? QStringLiteral("\r\n")
                                                                  : QStringLiteral("\n");
    // A list already written with another indentation keeps it.
    QString indent = QStringLiteral("  ");
    for (int i = span.first + 1; span.first >= 0 && i < span.end; ++i) {
        const QString content = withoutLineEnding(lines.at(i));
        const int lead = indentOf(content);
        if (content.mid(lead) == QLatin1String("-") || content.mid(lead).startsWith(QLatin1String("- "))) {
            indent = content.left(lead);
            break;
        }
    }

    QString block;
    if (!values.isEmpty()) {
        block = key + QLatin1Char(':') + ending;
        for (const QString &value : values)
            block += indent + QStringLiteral("- ") + written(value) + ending;
    }

    if (span.first < 0) {
        QString out = yaml;
        if (!out.isEmpty() && !out.endsWith(QLatin1Char('\n')))
            out += ending;
        return out + block;
    }
    return lines.mid(0, span.first).join(QString()) + block + lines.mid(span.end).join(QString());
}

QString renameKey(const QString &yaml, const QString &oldKey, const QString &newKey) {
    if (oldKey == newKey || newKey.isEmpty())
        return yaml;
    QStringList lines = splitLines(yaml);
    const Span span = findKey(lines, oldKey);
    // Two keys with one name would make the block unreadable, so a block
    // that already has the new key is left as it is.
    if (span.first < 0 || findKey(lines, newKey).first >= 0)
        return yaml;
    lines[span.first] = newKey + QLatin1Char(':') + lines.at(span.first).mid(valueStart(lines.at(span.first), oldKey));
    return lines.join(QString());
}

} // namespace Frontmatter
