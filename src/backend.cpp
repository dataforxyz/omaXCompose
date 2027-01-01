#include "backend.h"

#include <algorithm>
#include <limits>
#include <QDir>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHash>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QLockFile>
#include <QSet>
#include <QStandardPaths>
#include <QTextStream>
#include <QTextBoundaryFinder>
#include <QTimer>
#include <QVariantMap>
#include <xkbcommon/xkbcommon.h>

namespace {

constexpr int kMaxOutputBytes = 255;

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
    if (tokens.isEmpty() || tokens.size() > 10)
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

QStringList sequenceNames(const QString &text)
{
    static const QRegularExpression pattern(QStringLiteral(R"(<([^>]+)>)"));
    QStringList names;
    auto matches = pattern.globalMatch(text);
    while (matches.hasNext())
        names << matches.next().captured(1).trimmed();
    return names;
}

QString canonicalSequence(const QStringList &names)
{
    if (names.size() > 10)
        return {};
    QStringList keysyms;
    for (const QString &name : names) {
        const auto keysym = xkb_keysym_from_name(name.toLatin1().constData(), XKB_KEYSYM_NO_FLAGS);
        if (keysym == XKB_KEY_NoSymbol)
            return {};
        keysyms << QString::number(keysym);
    }
    return keysyms.join(QLatin1Char(' '));
}

bool validComposeSequence(const QString &sequence)
{
    static const QRegularExpression pattern(QStringLiteral(
        R"re(^\s*(?:(?:None\s+|!?\s*(?:~?(?:Ctrl|Lock|Caps|Shift|Alt|Meta)\s+)*)?<[^<>]+>\s*)+$)re"));
    return pattern.match(sequence).hasMatch();
}

bool validComposeResult(const QString &result)
{
    static const QRegularExpression pattern(
        QStringLiteral(R"re(^\s*(?:"(?:\\.|[^"\\])*"\s*([\w]+)?|([\w]+))\s*(?:#.*)?$)re"));
    const auto match = pattern.match(result);
    if (!match.hasMatch())
        return false;
    const QString keysym = match.captured(1).isEmpty() ? match.captured(2) : match.captured(1);
    return keysym.isEmpty()
        || xkb_keysym_from_name(keysym.toLatin1().constData(), XKB_KEYSYM_NO_FLAGS) != XKB_KEY_NoSymbol;
}

QVariantMap sequenceConflict(const QString &oldKeys, const QString &keys,
                             const QList<ComposeSequenceDefinition> &sequences)
{
    const QString normalizedOld = oldKeys.trimmed().simplified();
    const QString normalizedKeys = keys.trimmed().simplified();
    const QString canonical = canonicalSequence(normalizedKeys.split(QLatin1Char(' ')));
    if (canonical.isEmpty())
        return {};

    const QStringList candidateParts = canonical.split(QLatin1Char(' '));
    qsizetype oldSequenceIndex = -1;
    for (qsizetype index = 0; index < sequences.size(); ++index) {
        if (sequences.at(index).personal && sequences.at(index).names == normalizedOld)
            oldSequenceIndex = index;
    }
    QVariantMap inheritedOverride;
    for (qsizetype index = 0; index < sequences.size(); ++index) {
        if (index == oldSequenceIndex)
            continue;
        const ComposeSequenceDefinition &entry = sequences.at(index);
        const QStringList existingParts = entry.canonical.split(QLatin1Char(' '));
        const bool same = existingParts == candidateParts;
        if (same) {
            if (entry.personal) {
                return {{QStringLiteral("kind"), QStringLiteral("duplicate")},
                        {QStringLiteral("keys"), entry.names}};
            }
            if (inheritedOverride.isEmpty()) {
                inheritedOverride = {{QStringLiteral("kind"), QStringLiteral("override")},
                                     {QStringLiteral("keys"), entry.names}};
            }
            continue;
        }
        const bool prefix = (existingParts.size() < candidateParts.size()
                             && std::equal(existingParts.cbegin(), existingParts.cend(),
                                           candidateParts.cbegin()))
            || (candidateParts.size() < existingParts.size()
                && std::equal(candidateParts.cbegin(), candidateParts.cend(),
                              existingParts.cbegin()));
        if (prefix) {
            return {{QStringLiteral("kind"), QStringLiteral("overlap")},
                    {QStringLiteral("keys"), entry.names}};
        }
    }
    return inheritedOverride;
}

ParsedEntryLine parseEntryLine(const QString &line)
{
    static const QRegularExpression entryPattern(
        QStringLiteral(R"REGEX(^\s*((?:<[^>]+>\s*)+):\s*"((?:\\.|[^"\\])*)"(\s+#.*)?\s*$)REGEX"));
    const auto match = entryPattern.match(line);
    ParsedEntryLine entry;
    if (!match.hasMatch())
        return entry;
    entry.keys = sequenceNames(match.captured(1));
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
    QList<ComposeSequenceDefinition> sequences;
    bool collectSequences = false;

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

            if (collectSequences) {
                const qsizetype separator = line.indexOf(QLatin1Char(':'));
                if (separator >= 0 && validComposeResult(line.mid(separator + 1))) {
                    const QString sequence = line.left(separator);
                    if (validComposeSequence(sequence)) {
                        const QStringList names = sequenceNames(sequence);
                        const QString canonical = canonicalSequence(names);
                        if (!canonical.isEmpty())
                            sequences << ComposeSequenceDefinition{names.join(QLatin1Char(' ')), canonical,
                                                                  path == personalFile, lineNumber - 1};
                    }
                }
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

Backend::Backend(QObject *parent, const QString &composeFile, const QString &omarchyCommand)
    : QObject(parent),
      m_composeFile(composeFile.isEmpty()
                        ? qEnvironmentVariable("XCOMPOSEFILE", QDir::home().filePath(QStringLiteral(".XCompose")))
                        : composeFile),
      m_omarchyCommand(omarchyCommand.isEmpty()
                           ? QStandardPaths::findExecutable(QStringLiteral("omarchy"))
                           : omarchyCommand),
      m_applyProcess(new QProcess(this)),
      m_applyTimeout(new QTimer(this))
{
    m_applyTimeout->setSingleShot(true);
    m_applyTimeout->setInterval(120000);
    connect(m_applyTimeout, &QTimer::timeout, this, [this] {
        if (!m_applying)
            return;
        m_applying = false;
        m_applyError = tr("Applying Compose settings timed out.");
        m_applyProcess->kill();
        emit changed();
        emit applyFinished(false);
    });
    connect(m_applyProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || !m_applying)
            return;
        m_applyTimeout->stop();
        m_applying = false;
        m_applyError = tr("Could not start the Omarchy restart command: %1")
                           .arg(m_applyProcess->errorString());
        emit changed();
        emit applyFinished(false);
    });
    connect(m_applyProcess, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this](int exitCode, QProcess::ExitStatus exitStatus) {
        m_applyTimeout->stop();
        if (!m_applying)
            return;
        m_applying = false;
        if (exitStatus == QProcess::NormalExit && exitCode == 0) {
            m_applyError.clear();
            emit changed();
            emit applyFinished(true);
            return;
        }
        const QString details = QString::fromLocal8Bit(m_applyProcess->readAllStandardError()).trimmed();
        m_applyError = details.isEmpty()
            ? tr("The Omarchy restart command failed with exit code %1.").arg(exitCode)
            : tr("The Omarchy restart command failed: %1").arg(details);
        emit changed();
        emit applyFinished(false);
    });
    reload();
}

QVariantList Backend::entries() const
{
    return m_entries;
}

int Backend::characterCount(const QString &text) const
{
    QTextBoundaryFinder boundaries(QTextBoundaryFinder::Grapheme, text);
    int count = 0;
    while (boundaries.toNextBoundary() >= 0)
        ++count;
    return count;
}

int Backend::byteCount(const QString &text) const
{
    const qsizetype size = text.toUtf8().size();
    return static_cast<int>(qMin<qsizetype>(size, std::numeric_limits<int>::max()));
}

int Backend::maxOutputBytes() const
{
    return kMaxOutputBytes;
}

QString Backend::error() const
{
    return m_error;
}

QString Backend::actionError() const
{
    return m_actionError;
}

bool Backend::canApply() const
{
    return !m_omarchyCommand.isEmpty() && QFileInfo(m_omarchyCommand).isExecutable();
}

bool Backend::applying() const
{
    return m_applying;
}

QString Backend::applyError() const
{
    return m_applyError;
}

QVariantMap Backend::sequenceConflict(const QString &oldKeys, const QString &keys) const
{
    return ::sequenceConflict(oldKeys, keys, m_sequences);
}

bool Backend::applyChanges()
{
    if (m_applying || m_applyProcess->state() != QProcess::NotRunning)
        return false;
    if (!canApply()) {
        m_applyError = tr("Could not find the Omarchy command.");
        emit changed();
        emit applyFinished(false);
        return false;
    }

    m_applyError.clear();
    m_applying = true;
    emit changed();
    m_applyTimeout->start();
    m_applyProcess->start(m_omarchyCommand, {QStringLiteral("restart"), QStringLiteral("xcompose")});
    return true;
}

bool Backend::saveEntry(const QString &oldKeys, const QString &keys, const QString &value)
{
    m_actionError.clear();
    m_editConflict = false;
    // Log the reason only. Shortcut output can be private.
    const auto logFailure = qScopeGuard([this] {
        if (!m_actionError.isEmpty())
            qWarning().noquote() << "Shortcut not saved to" << m_composeFile + ":" << m_actionError;
    });
    const QString normalizedOld = oldKeys.trimmed().simplified();
    const QString normalizedKeys = keys.trimmed().simplified();
    if (normalizedKeys.count(QLatin1Char(' ')) >= 10) {
        m_actionError = tr("Use at most 10 keys, including Compose.");
        emit changed();
        return false;
    }
    if (value.contains(QChar::Null)) {
        m_actionError = QStringLiteral("Shortcut output cannot contain a null character.");
        emit changed();
        return false;
    }
    const int outputBytes = byteCount(value);
    if (outputBytes > kMaxOutputBytes) {
        m_actionError = tr("Output is %1 bytes. XCompose skips shortcuts over %2 bytes.")
                            .arg(outputBytes)
                            .arg(kMaxOutputBytes);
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
    reader.collectSequences = normalizedOld != normalizedKeys;
    reader.personalFile = QFileInfo(m_composeFile).canonicalFilePath();
    reader.readFile(m_composeFile);
    QList<QByteArray> lines;
    if (!readRawLines(m_composeFile, &lines, &m_actionError)) {
        emit changed();
        return false;
    }
    if (reader.collectSequences) {
        const QString localePath = lines.isEmpty() ? localeComposePath() : QString();
        if (!localePath.isEmpty())
            reader.readFile(localePath);
        m_sequences = reader.sequences;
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
        m_editConflict = true;
        m_actionError = tr("The original shortcut was removed. Review the file before saving.");
        emit changed();
        return false;
    }
    if (!normalizedOld.isEmpty()
        && (!reader.entries.contains(normalizedOld)
            || reader.entries.value(normalizedOld).source != QLatin1String("Personal")
            || displayedPersonalValue(m_entries, normalizedOld)
                != reader.entries.value(normalizedOld).value)) {
        m_editConflict = true;
        m_actionError = tr("This shortcut changed on disk. Review the current version before saving.");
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

    bool moveAfterIncludes = false;
    if (normalizedOld != normalizedKeys) {
        const QVariantMap conflict = ::sequenceConflict(normalizedOld, normalizedKeys,
                                                        reader.sequences);
        const QString kind = conflict.value(QStringLiteral("kind")).toString();
        if (kind == QLatin1String("duplicate")) {
            m_actionError = tr("A personal shortcut already uses those keys.");
            emit changed();
            return false;
        }
        if (kind == QLatin1String("overlap")) {
            m_actionError = tr("This sequence overlaps with %1. Use a different sequence.")
                                .arg(conflict.value(QStringLiteral("keys")).toString());
            emit changed();
            return false;
        }
        moveAfterIncludes = kind == QLatin1String("override");
    }

    QString newLine = composeEntryLine(normalizedKeys, value);
    if (oldLine >= 0 && moveAfterIncludes) {
        newLine += entryCommentForLine(lineContent(lines.takeAt(oldLine)));
        oldLine = -1;
    }
    if (oldLine >= 0) {
        const QByteArray oldEnding = lines.at(oldLine).endsWith("\r\n") ? QByteArray("\r\n")
            : lines.at(oldLine).endsWith('\n') ? QByteArray("\n") : QByteArray();
        lines[oldLine] = (newLine + entryCommentForLine(lineContent(lines.at(oldLine)))).toUtf8()
            + oldEnding;
    } else {
        if (lines.isEmpty() && normalizedOld.isEmpty()) {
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
    return deleteEntries({keys});
}

bool Backend::deleteEntries(const QStringList &keys)
{
    m_actionError.clear();
    const auto logFailure = qScopeGuard([this] {
        if (!m_actionError.isEmpty())
            qWarning().noquote() << "Shortcut not deleted from" << m_composeFile + ":" << m_actionError;
    });
    QSet<QString> selectedKeys;
    for (const QString &key : keys) {
        const QString normalized = key.simplified();
        if (normalized.isEmpty()) {
            m_actionError = QStringLiteral("Select at least one personal shortcut to remove.");
            emit changed();
            return false;
        }
        selectedKeys.insert(normalized);
    }
    if (selectedKeys.isEmpty()) {
        m_actionError = QStringLiteral("Select at least one personal shortcut to remove.");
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
    for (const QString &key : selectedKeys) {
        const auto entry = reader.entries.constFind(key);
        if (entry == reader.entries.cend() || entry->source != QLatin1String("Personal")) {
            m_actionError = QStringLiteral("Only personal shortcuts can be removed.");
            emit changed();
            return false;
        }
        if (displayedPersonalValue(m_entries, key) != entry->value) {
            m_actionError = QStringLiteral("A selected shortcut changed on disk. Reload before removing it.");
            emit changed();
            return false;
        }
    }

    QList<QByteArray> lines;
    if (!readRawLines(m_composeFile, &lines, &m_actionError)) {
        emit changed();
        return false;
    }
    QList<QByteArray> retained;
    QSet<QString> removed;
    for (const QByteArray &line : lines) {
        const ParsedEntryLine entry = parseEntryLine(lineContent(line));
        const QString keys = entry.keys.join(QLatin1Char(' '));
        if (selectedKeys.contains(keys)) {
            removed.insert(keys);
            continue;
        }
        retained << line;
    }
    if (removed != selectedKeys) {
        m_actionError = tr("A shortcut was not found in the personal file. Reload before removing it.");
        emit changed();
        return false;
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
    reader.collectSequences = true;
    const QString composeFile = m_composeFile;
    QFile personalFile(composeFile);
    m_personalFileReadable = !personalFile.exists() || personalFile.open(QIODevice::ReadOnly);
    if (!QFileInfo::exists(composeFile)) {
        m_entries.clear();
        ComposeReader localeReader;
        localeReader.collectSequences = true;
        localeReader.personalFile = QFileInfo(composeFile).canonicalFilePath();
        const QString localePath = localeComposePath();
        if (!localePath.isEmpty())
            localeReader.readFile(localePath);
        m_sequences = localeReader.sequences;
        m_error = QStringLiteral("Compose file not found: %1").arg(composeFile);
        emit changed();
        return;
    }

    reader.personalFile = QFileInfo(composeFile).canonicalFilePath();
    reader.readFile(composeFile);
    if (QFileInfo(composeFile).size() == 0) {
        const QString localePath = localeComposePath();
        if (!localePath.isEmpty()) {
            ComposeReader localeReader;
            localeReader.collectSequences = true;
            localeReader.personalFile = reader.personalFile;
            localeReader.readFile(localePath);
            reader.sequences.append(localeReader.sequences);
        }
    }
    QList<ComposeEntry> sortedEntries = reader.entries.values();
    std::sort(sortedEntries.begin(), sortedEntries.end(), [](const ComposeEntry &left,
                                                              const ComposeEntry &right) {
        return left.keys.localeAwareCompare(right.keys) < 0;
    });

    QVariantList rows;
    rows.reserve(sortedEntries.size());
    for (const ComposeEntry &entry : sortedEntries) {
        QVariantMap row;
        const int bytes = byteCount(entry.value);
        row.insert(QStringLiteral("keys"), entry.keys);
        row.insert(QStringLiteral("value"), entry.value);
        row.insert(QStringLiteral("source"), entry.source);
        row.insert(QStringLiteral("editable"), entry.source == QLatin1String("Personal"));
        row.insert(QStringLiteral("category"), entry.category);
        row.insert(QStringLiteral("byteCount"), bytes);
        row.insert(QStringLiteral("tooLong"), bytes > kMaxOutputBytes);
        rows << row;
    }

    m_entries = rows;
    m_sequences = reader.sequences;
    m_error = reader.errors.join(QLatin1Char('\n'));
    emit changed();
}

void Backend::runPluginCommand(const QString &command)
{
    if (!canApply() || m_trayIcon.value("busy").toBool())
        return;

    const bool listing = command == "list";
    m_trayIcon["busy"] = true;
    m_trayIcon.remove("error");
    emit trayIconChanged();

    auto *process = new QProcess(this);
    auto finish = [this, process, command, listing](bool success) {
        process->deleteLater();
        m_trayIcon["busy"] = false;
        if (listing) {
            m_trayIcon["available"] = false;
            m_trayIcon["enabled"] = false;
            const auto plugins = QJsonDocument::fromJson(process->readAllStandardOutput());
            success = success && plugins.isArray();
            if (success) {
                for (const auto &plugin : plugins.array()) {
                    const auto item = plugin.toObject();
                    if (item.value("id") == "omaxcompose") {
                        m_trayIcon["available"] = true;
                        m_trayIcon["enabled"] = item.value("enabled").toBool();
                        break;
                    }
                }
            }
        } else if (success) {
            m_trayIcon["enabled"] = command == "enable";
        }
        if (!success)
            m_trayIcon["error"] = listing ? tr("Could not read Omarchy plugins.")
                                          : tr("Could not change the tray icon.");
        emit trayIconChanged();
    };
    connect(process, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus status) {
        finish(status == QProcess::NormalExit && code == 0);
    });
    connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(false);
    });
    QTimer::singleShot(10000, process, &QProcess::kill);
    process->start(m_omarchyCommand, {"plugin", command, listing ? "--json" : "omaxcompose"});
}
