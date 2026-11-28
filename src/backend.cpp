#include "backend.h"

#include <algorithm>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSaveFile>
#include <QLockFile>
#include <QSet>
#include <QStandardPaths>
#include <QTextStream>
#include <QVariantMap>
#include <xkbcommon/xkbcommon.h>

namespace {

struct ComposeEntry {
    QString keys;
    QString value;
    QString source;
    QString category;
};

QString localeName()
{
    const QStringList names = {qEnvironmentVariable("LC_ALL"),
                               qEnvironmentVariable("LC_CTYPE"),
                               qEnvironmentVariable("LANG")};
    for (const QString &name : names) {
        if (!name.isEmpty())
            return name;
    }
    return QStringLiteral("C.UTF-8");
}

QString localeComposePath()
{
    QString locale = localeName();
    if (locale == QLatin1String("C") || locale == QLatin1String("POSIX"))
        locale = QStringLiteral("en_US.UTF-8");

    QStringList candidates;
    candidates << QStringLiteral("/usr/share/X11/locale/") + locale + QStringLiteral("/Compose");

    // Most locale names include an encoding. X11 also ships aliases without it.
    const qsizetype dot = locale.indexOf(QLatin1Char('.'));
    if (dot >= 0) {
        const QString withoutEncoding = locale.left(dot);
        candidates << QStringLiteral("/usr/share/X11/locale/") + withoutEncoding
                   + QStringLiteral("/Compose");
        candidates << QStringLiteral("/usr/share/X11/locale/") + withoutEncoding
                   + QStringLiteral(".UTF-8/Compose");
    }
    candidates << QStringLiteral("/usr/share/X11/locale/en_US.UTF-8/Compose");

    for (const QString &candidate : candidates) {
        if (QFileInfo::exists(candidate))
            return candidate;
    }
    return {};
}

QString sourceName(const QString &path)
{
    const QString clean = QDir::cleanPath(path);
    if (clean == QDir::home().filePath(QStringLiteral(".XCompose")))
        return QStringLiteral("Personal");
    if (clean.startsWith(QStringLiteral("/usr/share/omarchy/")))
        return QStringLiteral("Omarchy");
    return QStringLiteral("System");
}

QString categoryForHeading(QString heading)
{
    heading = heading.trimmed();
    static const QStringList known = {
        QStringLiteral("Identification"), QStringLiteral("Social profiles"),
        QStringLiteral("Agent phrases"), QStringLiteral("Emoji"),
        QStringLiteral("Typography")};
    for (const QString &category : known) {
        if (heading.startsWith(category, Qt::CaseInsensitive))
            return heading;
    }
    return {};
}

QString unescapeComposeString(const QString &raw)
{
    QString result;
    result.reserve(raw.size());
    for (qsizetype i = 0; i < raw.size(); ++i) {
        const QChar ch = raw.at(i);
        if (ch != QLatin1Char('\\') || i + 1 >= raw.size()) {
            result += ch;
            continue;
        }

        const QChar escaped = raw.at(++i);
        switch (escaped.unicode()) {
        case 'n': result += QLatin1Char('\n'); break;
        case 'r': result += QLatin1Char('\r'); break;
        case 't': result += QLatin1Char('\t'); break;
        case 'b': result += QLatin1Char('\b'); break;
        case 'f': result += QLatin1Char('\f'); break;
        case 'v': result += QLatin1Char('\v'); break;
        case '\\': result += QLatin1Char('\\'); break;
        case '"': result += QLatin1Char('"'); break;
        case 'x': {
            int value = 0;
            int digits = 0;
            while (i + 1 < raw.size() && digits < 2) {
                const ushort c = raw.at(i + 1).unicode();
                int nibble = -1;
                if (c >= '0' && c <= '9') nibble = c - '0';
                else if (c >= 'a' && c <= 'f') nibble = c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') nibble = c - 'A' + 10;
                if (nibble < 0) break;
                value = (value << 4) | nibble;
                ++i;
                ++digits;
            }
            result += digits ? QChar(value) : escaped;
            break;
        }
        default:
            if (escaped >= QLatin1Char('0') && escaped <= QLatin1Char('7')) {
                int value = escaped.unicode() - '0';
                int digits = 1;
                while (i + 1 < raw.size() && digits < 3) {
                    const QChar c = raw.at(i + 1);
                    if (c < QLatin1Char('0') || c > QLatin1Char('7'))
                        break;
                    value = (value << 3) | (c.unicode() - '0');
                    ++i;
                    ++digits;
                }
                result += QChar(value);
            } else {
                result += escaped;
            }
        }
    }
    return result;
}

QString escapedComposeString(const QString &value)
{
    QString result;
    result.reserve(value.size());
    for (const QChar ch : value) {
        switch (ch.unicode()) {
        case '\\': result += QStringLiteral("\\\\"); break;
        case '"': result += QStringLiteral("\\\""); break;
        case '\n': result += QStringLiteral("\\012"); break;
        case '\r': result += QStringLiteral("\\015"); break;
        case '\t': result += QStringLiteral("\\011"); break;
        case '\b': result += QStringLiteral("\\010"); break;
        case '\f': result += QStringLiteral("\\014"); break;
        case '\v': result += QStringLiteral("\\013"); break;
        default: result += ch;
        }
    }
    return result;
}

QString composeEntryLine(const QString &keys, const QString &value)
{
    QStringList tokens = keys.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    for (QString &token : tokens)
        token = QLatin1Char('<') + token + QLatin1Char('>');
    return tokens.join(QLatin1Char(' ')) + QStringLiteral(" : \"")
        + escapedComposeString(value) + QLatin1Char('"');
}

bool validKeys(const QString &keys)
{
    const QStringList tokens = keys.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (tokens.isEmpty() || tokens.size() > 16)
        return false;
    for (const QString &token : tokens) {
        if (token.contains(QLatin1Char('<')) || token.contains(QLatin1Char('>'))
            || token.contains(QLatin1Char(':')) || token.contains(QLatin1Char('"'))
            || token.contains(QLatin1Char('\\')) || token.contains(QChar::Null))
            return false;
        const QByteArray name = token.toLatin1();
        if (QString::fromLatin1(name) != token
            || xkb_keysym_from_name(name.constData(), XKB_KEYSYM_NO_FLAGS) == XKB_KEY_NoSymbol)
            return false;
    }
    return true;
}

QString writeTargetPath(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isSymLink())
        return info.absoluteFilePath();
    const QString target = info.symLinkTarget();
    return target.isEmpty() ? QString() : QFileInfo(target).absoluteFilePath();
}

bool readRawLines(const QString &path, QList<QByteArray> *lines, QString *error)
{
    QFile file(path);
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("Cannot read %1: %2").arg(path, file.errorString());
        return false;
    }
    const QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        *error = QStringLiteral("Cannot read %1: %2").arg(path, file.errorString());
        return false;
    }
    qsizetype start = 0;
    while (start < bytes.size()) {
        const qsizetype newline = bytes.indexOf('\n', start);
        if (newline < 0) {
            lines->append(bytes.mid(start));
            start = bytes.size();
        } else {
            lines->append(bytes.mid(start, newline - start + 1));
            start = newline + 1;
        }
    }
    return true;
}

QString lineContent(const QByteArray &rawLine)
{
    QByteArray line = rawLine;
    if (line.endsWith('\n'))
        line.chop(1);
    if (line.endsWith('\r'))
        line.chop(1);
    return QString::fromUtf8(line);
}

struct ParsedEntryLine {
    QStringList keys;
    QString value;
    QString trailingComment;
};

ParsedEntryLine parseEntryLine(const QString &line)
{
    static const QRegularExpression entryPattern(
        QStringLiteral(R"REGEX(^\s*((?:<[^>]+>\s*)+):\s*"((?:\\.|[^"\\])*)"(\s+#.*)?\s*$)REGEX"));
    static const QRegularExpression keyPattern(QStringLiteral(R"(<([^>]+)>)"));
    const auto match = entryPattern.match(line);
    ParsedEntryLine entry;
    if (!match.hasMatch())
        return entry;
    auto keyMatch = keyPattern.globalMatch(match.captured(1));
    while (keyMatch.hasNext())
        entry.keys << keyMatch.next().captured(1);
    entry.value = unescapeComposeString(match.captured(2));
    entry.trailingComment = match.captured(3);
    return entry;
}

QString entryCommentForLine(const QString &line)
{
    return parseEntryLine(line).trailingComment;
}

QString mutationLockPath(const QString &path)
{
    const QString target = writeTargetPath(path);
    return target.isEmpty() ? QString() : target + QStringLiteral(".omaxcompose.lock");
}

QString displayedPersonalValue(const QVariantList &entries, const QString &keys)
{
    for (const QVariant &entry : entries) {
        const QVariantMap row = entry.toMap();
        if (row.value(QStringLiteral("keys")).toString() == keys
            && row.value(QStringLiteral("editable")).toBool())
            return row.value(QStringLiteral("value")).toString();
    }
    return {};
}

bool writePersonalFile(const QString &path, const QByteArray &contents, QString *error)
{
    const QString parentPath = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(parentPath)) {
        *error = QStringLiteral("Cannot create directory %1").arg(parentPath);
        return false;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        *error = QStringLiteral("Cannot write %1: %2").arg(path, file.errorString());
        return false;
    }
    if (file.write(contents) != contents.size()) {
        *error = QStringLiteral("Cannot write %1: %2").arg(path, file.errorString());
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        *error = QStringLiteral("Cannot save %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

class ComposeReader
{
public:
    QString personalFile;
    QHash<QString, ComposeEntry> entries;
    QStringList errors;

    void readFile(QString path, int depth = 0)
    {
        if (depth > 24) {
            errors << QStringLiteral("Include nesting is too deep at %1").arg(path);
            return;
        }

        QFileInfo info(path);
        if (info.exists()) {
            const QString canonical = info.canonicalFilePath();
            if (!canonical.isEmpty())
                path = canonical;
        } else {
            path = QDir::cleanPath(path);
        }
        if (m_readPaths.contains(path))
            return;

        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            errors << QStringLiteral("Cannot read %1: %2").arg(path, file.errorString());
            return;
        }
        m_readPaths.insert(path);

        QTextStream stream(&file);
        QString category = QStringLiteral("General");
        int lineNumber = 0;
        static const QRegularExpression includePattern(
            QStringLiteral(R"REGEX(^\s*include\s+"((?:\\.|[^"\\])*)"\s*(?:#.*)?$)REGEX"));

        while (!stream.atEnd()) {
            const QString line = stream.readLine();
            ++lineNumber;
            const QString trimmed = line.trimmed();

            if (trimmed.startsWith(QLatin1Char('#'))) {
                const QString heading = categoryForHeading(trimmed.mid(1));
                if (!heading.isEmpty())
                    category = heading;
                continue;
            }

            const auto includeMatch = includePattern.match(line);
            if (includeMatch.hasMatch()) {
                const QString includeSpec = unescapeComposeString(includeMatch.captured(1));
                const QString expanded = expandInclude(includeSpec, path);
                if (!expanded.isEmpty())
                    readFile(expanded, depth + 1);
                continue;
            }

            const ParsedEntryLine parsed = parseEntryLine(line);
            if (parsed.keys.isEmpty())
                continue;

            ComposeEntry entry;
            entry.keys = parsed.keys.join(QLatin1Char(' '));
            entry.value = parsed.value;
            entry.source = path == personalFile ? QStringLiteral("Personal") : sourceName(path);
            entry.category = category;
            entries.insert(entry.keys, entry); // XCompose's later definition wins.

            Q_UNUSED(lineNumber);
        }
    }

private:
    QSet<QString> m_readPaths;

    QString expandInclude(const QString &spec, const QString &includingFile)
    {
        QString expanded = spec;
        const QString home = QDir::homePath();
        expanded.replace(QStringLiteral("%H"), home);
        expanded.replace(QStringLiteral("%S"), QStringLiteral("/usr/share/X11/locale"));
        expanded.replace(QStringLiteral("%L"), localeComposePath());
        if (expanded.startsWith(QStringLiteral("~/")))
            expanded.replace(0, 1, home);
        if (expanded.contains(QLatin1Char('%'))) {
            errors << QStringLiteral("Unsupported include token in %1: %2")
                          .arg(includingFile, spec);
            return {};
        }
        if (QDir::isRelativePath(expanded))
            expanded = QFileInfo(includingFile).dir().filePath(expanded);
        if (!QFileInfo::exists(expanded)) {
            errors << QStringLiteral("Included file does not exist: %1").arg(expanded);
            return {};
        }
        return expanded;
    }
};

} // namespace

Backend::Backend(QObject *parent, const QString &composeFile)
    : QObject(parent), m_composeFile(composeFile.isEmpty() ? qEnvironmentVariable("XCOMPOSEFILE", QDir::home().filePath(QStringLiteral(".XCompose"))) : composeFile)
{
    reload();
}

QVariantList Backend::entries() const
{
    return m_entries;
}

QString Backend::error() const
{
    return m_error;
}

QString Backend::actionError() const
{
    return m_actionError;
}

bool Backend::saveEntry(const QString &oldKeys, const QString &keys, const QString &value)
{
    m_actionError.clear();
    const QString normalizedOld = oldKeys.trimmed().simplified();
    const QString normalizedKeys = keys.trimmed().simplified();
    if (value.contains(QChar::Null)) {
        m_actionError = QStringLiteral("Shortcut output cannot contain a null character.");
        emit changed();
        return false;
    }
    if (!validKeys(normalizedKeys)) {
        m_actionError = QStringLiteral("Enter a valid sequence of key names.");
        emit changed();
        return false;
    }

    const QString targetPath = writeTargetPath(m_composeFile);
    if (targetPath.isEmpty()) {
        m_actionError = QStringLiteral("Cannot save through a broken symbolic link.");
        emit changed();
        return false;
    }
    QLockFile lock(mutationLockPath(m_composeFile));
    lock.setStaleLockTime(30000);
    if (!lock.tryLock()) {
        m_actionError = lock.error() == QLockFile::PermissionError
            ? QStringLiteral("Cannot create the compose file lock. Check directory permissions.")
            : QStringLiteral("Another OmaXCompose write is in progress.");
        emit changed();
        return false;
    }

    ComposeReader reader;
    reader.personalFile = QFileInfo(m_composeFile).canonicalFilePath();
    reader.readFile(m_composeFile);
    QList<QByteArray> lines;
    if (!readRawLines(m_composeFile, &lines, &m_actionError)) {
        emit changed();
        return false;
    }
    int oldLine = -1;
    int targetLine = -1;
    for (int index = 0; index < lines.size(); ++index) {
        const ParsedEntryLine entry = parseEntryLine(lineContent(lines.at(index)));
        if (entry.keys.isEmpty())
            continue;
        const QString lineSequence = entry.keys.join(QLatin1Char(' '));
        if (!normalizedOld.isEmpty() && lineSequence == normalizedOld)
            oldLine = index;
        if (lineSequence == normalizedKeys)
            targetLine = index;
    }

    if (!normalizedOld.isEmpty() && oldLine < 0) {
        m_actionError = QStringLiteral("That personal shortcut no longer exists. Reload and try again.");
        emit changed();
        return false;
    }
    if (!normalizedOld.isEmpty()
        && (!reader.entries.contains(normalizedOld)
            || reader.entries.value(normalizedOld).source != QLatin1String("Personal")
            || displayedPersonalValue(m_entries, normalizedOld)
                != reader.entries.value(normalizedOld).value)) {
        m_actionError = QStringLiteral("This shortcut changed on disk. Reload before editing it.");
        emit changed();
        return false;
    }
    if (targetLine >= 0 && targetLine != oldLine) {
        m_actionError = QStringLiteral("A personal shortcut already uses those keys.");
        emit changed();
        return false;
    }
    if (normalizedOld.isEmpty() && reader.entries.contains(normalizedKeys)
        && reader.entries.value(normalizedKeys).source == QLatin1String("Personal")) {
        m_actionError = QStringLiteral("A personal shortcut already uses those keys.");
        emit changed();
        return false;
    }

    const QString newLine = composeEntryLine(normalizedKeys, value);
    if (oldLine >= 0) {
        const QByteArray oldEnding = lines.at(oldLine).endsWith("\r\n") ? QByteArray("\r\n")
            : lines.at(oldLine).endsWith('\n') ? QByteArray("\n") : QByteArray();
        lines[oldLine] = (newLine + entryCommentForLine(lineContent(lines.at(oldLine)))).toUtf8()
            + oldEnding;
    } else {
        if (lines.isEmpty() && !reader.entries.size()) {
            const QString localePath = localeComposePath();
            if (!localePath.isEmpty())
                lines << QByteArray("include \"%L\"\n");
        }
        if (!lines.isEmpty() && !lines.last().endsWith('\n'))
            lines.last().append('\n');
        lines << newLine.toUtf8() + QByteArray("\n");
    }
    QByteArray contents;
    for (const QByteArray &line : lines)
        contents += line;
    if (!writePersonalFile(targetPath, contents, &m_actionError)) {
        emit changed();
        return false;
    }
    reload();
    return true;
}

bool Backend::deleteEntry(const QString &keys)
{
    m_actionError.clear();
    const QString normalizedKeys = keys.trimmed().simplified();
    const QString targetPath = writeTargetPath(m_composeFile);
    if (targetPath.isEmpty()) {
        m_actionError = QStringLiteral("Cannot save through a broken symbolic link.");
        emit changed();
        return false;
    }
    QLockFile lock(mutationLockPath(m_composeFile));
    lock.setStaleLockTime(30000);
    if (!lock.tryLock()) {
        m_actionError = lock.error() == QLockFile::PermissionError
            ? QStringLiteral("Cannot create the compose file lock. Check directory permissions.")
            : QStringLiteral("Another OmaXCompose write is in progress.");
        emit changed();
        return false;
    }
    ComposeReader reader;
    reader.personalFile = QFileInfo(m_composeFile).canonicalFilePath();
    reader.readFile(m_composeFile);
    if (!reader.entries.contains(normalizedKeys)
        || reader.entries.value(normalizedKeys).source != QLatin1String("Personal")) {
        m_actionError = QStringLiteral("Only personal shortcuts can be removed.");
        emit changed();
        return false;
    }
    if (displayedPersonalValue(m_entries, normalizedKeys)
        != reader.entries.value(normalizedKeys).value) {
        m_actionError = QStringLiteral("This shortcut changed on disk. Reload before removing it.");
        emit changed();
        return false;
    }

    QList<QByteArray> lines;
    if (!readRawLines(m_composeFile, &lines, &m_actionError)) {
        emit changed();
        return false;
    }
    QList<QByteArray> retained;
    for (const QByteArray &line : lines) {
        const ParsedEntryLine entry = parseEntryLine(lineContent(line));
        if (entry.keys.join(QLatin1Char(' ')) == normalizedKeys)
            continue;
        retained << line;
    }
    QByteArray contents;
    for (const QByteArray &line : retained)
        contents += line;
    if (!writePersonalFile(targetPath, contents, &m_actionError)) {
        emit changed();
        return false;
    }
    reload();
    return true;
}

void Backend::reload()
{
    ComposeReader reader;
    const QString composeFile = m_composeFile;
    if (!QFileInfo::exists(composeFile)) {
        m_entries.clear();
        m_error = QStringLiteral("Compose file not found: %1").arg(composeFile);
        emit changed();
        return;
    }

    reader.personalFile = QFileInfo(composeFile).canonicalFilePath();
    reader.readFile(composeFile);
    QList<ComposeEntry> sortedEntries = reader.entries.values();
    std::sort(sortedEntries.begin(), sortedEntries.end(), [](const ComposeEntry &left,
                                                              const ComposeEntry &right) {
        return left.keys.localeAwareCompare(right.keys) < 0;
    });

    QVariantList rows;
    rows.reserve(sortedEntries.size());
    for (const ComposeEntry &entry : sortedEntries) {
        QVariantMap row;
        row.insert(QStringLiteral("keys"), entry.keys);
        row.insert(QStringLiteral("value"), entry.value);
        row.insert(QStringLiteral("source"), entry.source);
        row.insert(QStringLiteral("editable"), entry.source == QLatin1String("Personal"));
        row.insert(QStringLiteral("category"), entry.category);
        rows << row;
    }

    m_entries = rows;
    m_error = reader.errors.join(QLatin1Char('\n'));
    emit changed();
}
