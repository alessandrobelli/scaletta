#pragma once

#include <QString>
#include <QStringList>

// The YAML block at the top of a Markdown file, between two `---` lines.
// Scaletta keeps where a piece sits and what is ticked on it there, so the
// writing itself stays free of markers. Only the lines of the key being set
// are ever rewritten: everything else in the block, and the whole body,
// comes back byte for byte.
namespace Frontmatter {

struct Parts {
    // Whether the text started with a frontmatter block.
    bool has = false;
    // The opening and closing delimiter lines, line ending included, kept so
    // a file with Windows line endings is written back as it was.
    QString open;
    QString close;
    // The lines between the delimiters, each with its line ending.
    QString yaml;
    // Everything after the closing delimiter line.
    QString body;
};

// A block is recognised only when the text starts with a `---` line and a
// later line is `---` or `...`. Otherwise `has` is false and the body is
// the whole text.
Parts split(const QString &text);

// The inverse of split(): join(split(text)) == text for every text. When
// `has` is false but `yaml` was filled in afterwards, a block is created
// with `---` delimiters and Unix line endings.
QString join(const Parts &parts);

// The values of a list key. Reads the block form (`key:` followed by
// `  - value` lines), the flow form (`key: [a, b]`) and a single scalar
// (`key: value`, one item). Quotes around a value are removed. Empty when
// the key is absent or has no value.
QStringList list(const QString &yaml, const QString &key);

// The block with the key set to the values, written in block form. The
// key's own lines are replaced where they stand; a new key goes at the end;
// an empty list removes the key. Values that YAML would misread (containing
// `: `, ` #`, starting with a symbol such as `[`, `{`, `*`, `&`, `!`, `|`,
// `>`, `'`, `"`, `%`, `@`, `-`, or with leading or trailing spaces) are
// double-quoted. No other line changes.
QString setList(const QString &yaml, const QString &key, const QStringList &values);

// The block with one key's name changed and its value lines left alone.
// Unchanged when the old key is absent.
QString renameKey(const QString &yaml, const QString &oldKey, const QString &newKey);

}  // namespace Frontmatter
