#include "trainerparty.h"

#include <QFile>
#include <QRegularExpression>

static bool isBlank(const QString &line) {
    return line.trimmed().isEmpty();
}

static const QRegularExpression &blockHeaderRegex() {
    static const QRegularExpression re("^===\\s*(\\S+)\\s*===");
    return re;
}


/*
 * TrainerMon
 */

const QStringList &TrainerMon::statNames() {
    static const QStringList names = {"HP", "Atk", "Def", "SpA", "SpD", "Spe"};
    return names;
}

QMap<QString, int> TrainerMon::parseStats(const QString &text) {
    QMap<QString, int> stats;
    static const QRegularExpression re("^\\s*(\\d+)\\s+(\\w+)\\s*$");
    for (const QString &part : text.split('/')) {
        auto match = re.match(part);
        if (!match.hasMatch())
            continue;
        // Match stat names case-insensitively, but store the canonical spelling.
        for (const QString &name : statNames()) {
            if (name.compare(match.captured(2), Qt::CaseInsensitive) == 0) {
                stats.insert(name, match.captured(1).toInt());
                break;
            }
        }
    }
    return stats;
}

QString TrainerMon::formatStats(const QMap<QString, int> &stats) {
    QStringList parts;
    for (const QString &name : statNames()) {
        if (stats.contains(name))
            parts.append(QString("%1 %2").arg(stats.value(name)).arg(name));
    }
    return parts.join(" / ");
}

TrainerMon TrainerMon::fromLines(const QStringList &lines) {
    TrainerMon mon;
    mon.sourceLines = lines;
    if (lines.isEmpty())
        return mon;

    // First line: [Nickname (]Species[)] [(M|F)] [@ Item]
    QString first = lines.first().trimmed();
    static const QRegularExpression itemRe("^(.*?)\\s*@\\s*(.+)$");
    auto match = itemRe.match(first);
    if (match.hasMatch()) {
        first = match.captured(1);
        mon.item = match.captured(2).trimmed();
    }
    static const QRegularExpression genderRe("^(.*?)\\s*\\((M|F)\\)$");
    match = genderRe.match(first);
    if (match.hasMatch()) {
        first = match.captured(1);
        mon.gender = match.captured(2);
    }
    static const QRegularExpression nicknameRe("^(.+?)\\s*\\(([^()]+)\\)$");
    match = nicknameRe.match(first);
    if (match.hasMatch()) {
        mon.nickname = match.captured(1).trimmed();
        mon.species = match.captured(2).trimmed();
    } else {
        mon.species = first.trimmed();
    }

    static const QRegularExpression natureSuffixRe("^(\\S+)\\s+Nature$");
    static const QRegularExpression keyValueRe("^([^:]+):\\s*(.*)$");
    for (int i = 1; i < lines.length(); i++) {
        const QString &raw = lines.at(i);
        const QString line = raw.trimmed();
        if (line.startsWith("-")) {
            mon.moves.append(line.mid(1).trimmed());
            continue;
        }
        match = natureSuffixRe.match(line);
        if (match.hasMatch()) {
            mon.nature = match.captured(1);
            mon.natureAsSuffix = true;
            continue;
        }
        match = keyValueRe.match(line);
        if (match.hasMatch()) {
            const QString key = match.captured(1).trimmed();
            const QString value = match.captured(2).trimmed();
            if (key == "Level")        { mon.level = value; continue; }
            if (key == "Ability")      { mon.ability = value; continue; }
            if (key == "Nature")       { mon.nature = value; mon.natureAsSuffix = false; continue; }
            if (key == "Ball")         { mon.ball = value; continue; }
            if (key == "Shiny")        { mon.shiny = value; continue; }
            if (key == "IVs")          { mon.ivs = value; continue; }
            if (key == "EVs")          { mon.evs = value; continue; }
        }
        mon.extraLines.append(raw);
    }
    return mon;
}

QStringList TrainerMon::toLines() const {
    QStringList lines;
    QString first = this->species;
    if (!this->nickname.isEmpty())
        first = QString("%1 (%2)").arg(this->nickname).arg(this->species);
    if (!this->gender.isEmpty())
        first += QString(" (%1)").arg(this->gender);
    if (!this->item.isEmpty())
        first += QString(" @ %1").arg(this->item);
    lines.append(first);

    if (!this->level.isEmpty())   lines.append("Level: " + this->level);
    if (!this->ability.isEmpty()) lines.append("Ability: " + this->ability);
    if (!this->ivs.isEmpty())     lines.append("IVs: " + this->ivs);
    if (!this->evs.isEmpty())     lines.append("EVs: " + this->evs);
    if (!this->nature.isEmpty())
        lines.append(this->natureAsSuffix ? this->nature + " Nature" : "Nature: " + this->nature);
    if (!this->ball.isEmpty())    lines.append("Ball: " + this->ball);
    if (!this->shiny.isEmpty())   lines.append("Shiny: " + this->shiny);
    lines.append(this->extraLines);
    for (const QString &move : this->moves)
        lines.append("- " + move);
    return lines;
}

bool TrainerMon::sameContent(const TrainerMon &o) const {
    return nickname == o.nickname && species == o.species && gender == o.gender && item == o.item
        && level == o.level && ability == o.ability && nature == o.nature && ball == o.ball
        && shiny == o.shiny && ivs == o.ivs && evs == o.evs && moves == o.moves
        && extraLines == o.extraLines && natureAsSuffix == o.natureAsSuffix;
}


/*
 * Trainer
 */

QString Trainer::headerValue(const QString &key) const {
    for (const auto &pair : this->header) {
        if (pair.first == key)
            return pair.second;
    }
    return QString();
}

bool Trainer::hasHeader(const QString &key) const {
    for (const auto &pair : this->header) {
        if (pair.first == key)
            return true;
    }
    return false;
}

void Trainer::setHeaderValue(const QString &key, const QString &value) {
    for (int i = 0; i < this->header.length(); i++) {
        if (this->header.at(i).first == key) {
            if (value.isEmpty()) {
                this->header.removeAt(i);
            } else {
                this->header[i].second = value;
            }
            return;
        }
    }
    if (!value.isEmpty())
        this->header.append(qMakePair(key, value));
}

bool Trainer::sameContent(const Trainer &o) const {
    if (id != o.id || header != o.header || party.length() != o.party.length())
        return false;
    for (int i = 0; i < party.length(); i++) {
        if (!party.at(i).sameContent(o.party.at(i)))
            return false;
    }
    return true;
}


/*
 * TrainerPartyFile
 */

bool TrainerPartyFile::load(const QString &filepath, QString *error) {
    QFile file(filepath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    QString text = QString::fromUtf8(file.readAll());
    m_filepath = filepath;
    m_newline = text.contains("\r\n") ? "\r\n" : "\n";
    m_trailingNewline = text.endsWith('\n');
    if (m_trailingNewline)
        text.chop(m_newline.length());
    m_lines = text.split(m_newline);
    index();
    return true;
}

void TrainerPartyFile::index() {
    m_blocks.clear();
    m_order.clear();
    QString currentId;
    int currentStart = -1;
    for (int i = 0; i < m_lines.length(); i++) {
        if (!m_lines.at(i).startsWith("==="))
            continue;
        if (currentStart >= 0)
            m_blocks.insert(currentId, qMakePair(currentStart, i));
        auto match = blockHeaderRegex().match(m_lines.at(i));
        if (match.hasMatch()) {
            currentId = match.captured(1);
            currentStart = i;
            m_order.append(currentId);
        } else {
            currentStart = -1;
        }
    }
    if (currentStart >= 0)
        m_blocks.insert(currentId, qMakePair(currentStart, int(m_lines.length())));
}

int TrainerPartyFile::lineNumber(const QString &trainerId) const {
    return m_blocks.contains(trainerId) ? m_blocks.value(trainerId).first + 1 : 0;
}

Trainer TrainerPartyFile::trainer(const QString &trainerId) const {
    Trainer trainer;
    trainer.id = trainerId;
    if (!m_blocks.contains(trainerId))
        return trainer;

    auto range = m_blocks.value(trainerId);
    QStringList content = m_lines.mid(range.first + 1, range.second - range.first - 1);
    while (!content.isEmpty() && isBlank(content.last()))
        content.removeLast();
    while (!content.isEmpty() && isBlank(content.first()))
        content.removeFirst();

    // Split into paragraphs separated by blank lines.
    QList<QStringList> paragraphs;
    QStringList current;
    for (const QString &line : content) {
        if (isBlank(line)) {
            if (!current.isEmpty()) paragraphs.append(current);
            current.clear();
        } else {
            current.append(line);
        }
    }
    if (!current.isEmpty()) paragraphs.append(current);
    if (paragraphs.isEmpty())
        return trainer;

    static const QRegularExpression keyValueRe("^([^:]+):\\s*(.*)$");
    trainer.sourceHeaderLines = paragraphs.takeFirst();
    for (const QString &line : trainer.sourceHeaderLines) {
        auto match = keyValueRe.match(line.trimmed());
        if (match.hasMatch()) {
            trainer.header.append(qMakePair(match.captured(1).trimmed(), match.captured(2).trimmed()));
        } else {
            trainer.header.append(qMakePair(QString(), line));
        }
    }
    for (const QStringList &paragraph : paragraphs)
        trainer.party.append(TrainerMon::fromLines(paragraph));
    return trainer;
}

QStringList TrainerPartyFile::serializeLines(const Trainer &trainer, bool reuseSourceText, int trailingBlankLines) const {
    Trainer original = this->trainer(trainer.id);
    bool haveOriginal = m_blocks.contains(trainer.id);

    QStringList lines;
    if (haveOriginal && reuseSourceText) {
        lines.append(m_lines.at(m_blocks.value(trainer.id).first));
    } else {
        lines.append(QString("=== %1 ===").arg(trainer.id));
    }

    if (reuseSourceText && haveOriginal && trainer.header == original.header) {
        lines.append(original.sourceHeaderLines);
    } else {
        for (const auto &pair : trainer.header)
            lines.append(pair.first.isEmpty() ? pair.second : QString("%1: %2").arg(pair.first).arg(pair.second));
    }

    for (const TrainerMon &mon : trainer.party) {
        lines.append(QString());
        if (reuseSourceText && !mon.sourceLines.isEmpty() && mon.sameContent(TrainerMon::fromLines(mon.sourceLines))) {
            lines.append(mon.sourceLines);
        } else {
            lines.append(mon.toLines());
        }
    }
    for (int i = 0; i < trailingBlankLines; i++)
        lines.append(QString());
    return lines;
}

QString TrainerPartyFile::serialize(const Trainer &trainer, bool reuseSourceText) const {
    return serializeLines(trainer, reuseSourceText, 0).join(m_newline);
}

bool TrainerPartyFile::setTrainer(const Trainer &trainer) {
    if (!m_blocks.contains(trainer.id))
        return false;
    if (trainer.sameContent(this->trainer(trainer.id)))
        return false;

    auto range = m_blocks.value(trainer.id);
    // Keep the same number of blank lines that separated this block from the next one.
    int trailing = 0;
    for (int i = range.second - 1; i > range.first && isBlank(m_lines.at(i)); i--)
        trailing++;
    if (trailing == 0 && range.second < m_lines.length())
        trailing = 1;

    QStringList newLines = serializeLines(trainer, true, trailing);
    QStringList result = m_lines.mid(0, range.first);
    result.append(newLines);
    result.append(m_lines.mid(range.second));
    m_lines = result;
    index();
    return true;
}

bool TrainerPartyFile::insertTrainer(const Trainer &trainer, const QString &afterTrainerId) {
    if (trainer.id.isEmpty() || m_blocks.contains(trainer.id))
        return false;

    int insertAt = int(m_lines.length());
    if (m_blocks.contains(afterTrainerId))
        insertAt = m_blocks.value(afterTrainerId).second;

    // Blocks keep their trailing blank lines, so the new block goes after them. Make sure there's one blank
    // line before it, and one after it if another block follows.
    QStringList newLines;
    if (insertAt > 0 && !isBlank(m_lines.at(insertAt - 1)))
        newLines.append(QString());
    newLines.append(serializeLines(trainer, false, insertAt < m_lines.length() ? 1 : 0));

    QStringList result = m_lines.mid(0, insertAt);
    result.append(newLines);
    result.append(m_lines.mid(insertAt));
    m_lines = result;
    index();
    return true;
}

QString TrainerPartyFile::text() const {
    QString text = m_lines.join(m_newline);
    if (m_trailingNewline)
        text += m_newline;
    return text;
}

bool TrainerPartyFile::save(QString *error) {
    QFile file(m_filepath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = file.errorString();
        return false;
    }
    file.write(text().toUtf8());
    return true;
}
