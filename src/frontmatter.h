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

// A block is recognised only when the text starts with a `---` line, a
// later line is `---` or `...`, and what stands between them reads as
// fields (`key:` lines and what belongs to them). Prose between two rules
// is prose: `has` is false and the body is the whole text, so a note that
// opens with a rule is never half hidden.
Parts split(const QString &text);

// The inverse of split(): join(split(text)) == text for every text. When
// `has` is false but `yaml` was filled in afterwards, a block is created
// with `---` delimiters and Unix line endings.
QString join(const Parts &parts);

// The values of a list key. Reads the block form (`key:` followed by
// `  - value` lines), the flow form (`key: [a, b]`) and a single scalar
// (`key: value`, one item). The key may be quoted or followed by a space
// before its colon. Quotes around a value are removed and the escapes of a
// double-quoted one are read. Empty when the key is absent or has no value.
QStringList list(const QString &yaml, const QString &key);

// The block with the key set to the values, written in block form. The
// key's own lines are replaced where they stand; a new key goes at the end;
// an empty list removes the key. Values that YAML would misread (containing
// `: `, ` #`, starting with a symbol such as `[`, `{`, `*`, `&`, `!`, `|`,
// `>`, `'`, `"`, `%`, `@`, `-`, or with leading or trailing spaces) are
// double-quoted. No other line changes.
//
// A key written in a way this does not fully read (comments among its
// lines, maps or nested lists as items, block scalars) is left exactly as
// it is, and so is an empty key: the block comes back unchanged, which the
// caller can tell by comparing.
QString setList(const QString &yaml, const QString &key, const QStringList &values);

// The block with one key's name changed and its value lines left alone.
// Unchanged when the old key is absent.
QString renameKey(const QString &yaml, const QString &oldKey, const QString &newKey);

}  // namespace Frontmatter
