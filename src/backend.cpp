#include "backend.h"

#include <algorithm>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTextStream>
#include <QVariantMap>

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
        static const QRegularExpression entryPattern(
            QStringLiteral(R"REGEX(^\s*((?:<[^>]+>\s*)+):\s*"((?:\\.|[^"\\])*)")REGEX"));
        static const QRegularExpression keyPattern(QStringLiteral(R"(<([^>]+)>)"));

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

            const auto match = entryPattern.match(line);
            if (!match.hasMatch())
                continue;

            QStringList keys;
            auto keyMatch = keyPattern.globalMatch(match.captured(1));
            while (keyMatch.hasNext())
                keys << keyMatch.next().captured(1);
            if (keys.isEmpty())
                continue;

            ComposeEntry entry;
            entry.keys = keys.join(QLatin1Char(' '));
            entry.value = unescapeComposeString(match.captured(2));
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
        row.insert(QStringLiteral("category"), entry.category);
        rows << row;
    }

    m_entries = rows;
    m_error = reader.errors.join(QLatin1Char('\n'));
    emit changed();
}
