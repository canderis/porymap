#pragma once
#ifndef TRAINERPARTY_H
#define TRAINERPARTY_H

#include <QString>
#include <QStringList>
#include <QList>
#include <QPair>
#include <QMap>
#include <QHash>

// Reads and writes trainer parties in the "competitive syntax" .party format used by
// pokeemerald-expansion (src/data/trainers.party), which is processed by trainerproc.
//
// A trainer block starts with "=== TRAINER_X ===" and runs until the next line starting
// with "===" (or the end of the file). It holds "Key: Value" header lines, a blank line,
// and then each Pokémon in Showdown export format, separated by blank lines.
//
// Values are kept as the raw strings found in the file, so that anything the user doesn't
// change is written back exactly as it was. Lines that aren't understood are preserved.

struct TrainerMon {
    QString nickname;
    QString species;
    QString gender;   // "M", "F" or empty
    QString item;
    QString level;    // Raw values, empty if the line is absent
    QString ability;
    QString nature;
    QString ball;
    QString shiny;
    QString ivs;      // e.g. "0 HP / 0 Atk / 0 Def / 0 SpA / 0 SpD / 0 Spe"
    QString evs;
    QStringList moves;
    QStringList extraLines;   // Unrecognized lines, written back verbatim
    bool natureAsSuffix = false; // "Adamant Nature" instead of "Nature: Adamant"

    QStringList sourceLines;  // Original text, reused when the Pokémon is unchanged

    bool sameContent(const TrainerMon &other) const;
    QStringList toLines() const;

    static TrainerMon fromLines(const QStringList &lines);

    // Stat spreads ("252 HP / 4 Def") <-> map of stat name to value.
    static const QStringList &statNames(); // HP, Atk, Def, SpA, SpD, Spe
    static QMap<QString, int> parseStats(const QString &text);
    static QString formatStats(const QMap<QString, int> &stats);
};

struct Trainer {
    QString id;
    // Header lines in file order. A pair with an empty key holds a raw line that isn't "Key: Value".
    QList<QPair<QString, QString>> header;
    QList<TrainerMon> party;

    QStringList sourceHeaderLines;

    QString headerValue(const QString &key) const;
    bool hasHeader(const QString &key) const;
    void setHeaderValue(const QString &key, const QString &value); // Empty value removes the line

    bool sameContent(const Trainer &other) const;
};

class TrainerPartyFile {
public:
    bool load(const QString &filepath, QString *error = nullptr);
    bool save(QString *error = nullptr);

    QString filepath() const { return m_filepath; }
    QStringList trainerIds() const { return m_order; }
    bool contains(const QString &trainerId) const { return m_blocks.contains(trainerId); }
    // 1-based line number of the trainer's "===" line, or 0 if not found.
    int lineNumber(const QString &trainerId) const;

    Trainer trainer(const QString &trainerId) const;
    // Replaces the trainer's block in memory. Returns true if anything changed.
    bool setTrainer(const Trainer &trainer);
    // Adds a new trainer block after the given trainer's block (or at the end of the file). Returns false if the id exists.
    bool insertTrainer(const Trainer &trainer, const QString &afterTrainerId = QString());

    QString serialize(const Trainer &trainer, bool reuseSourceText = true) const;
    QString text() const;

private:
    QString m_filepath;
    QStringList m_lines;
    QString m_newline = "\n";
    bool m_trailingNewline = true;
    QHash<QString, QPair<int, int>> m_blocks; // id -> [start, end) line range, start is the "===" line
    QStringList m_order;

    void index();
    QStringList serializeLines(const Trainer &trainer, bool reuseSourceText, int trailingBlankLines) const;
};

#endif // TRAINERPARTY_H
