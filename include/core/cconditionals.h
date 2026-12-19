#pragma once
#ifndef CCONDITIONALS_H
#define CCONDITIONALS_H

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

// A small C preprocessor subset for reading decomp data files that are full of
// "#if P_UPDATED_ABILITIES >= GEN_4" style switches. It knows object-like #defines,
// evaluates #if/#elif expressions (arithmetic, comparisons, logical operators, defined()),
// and filters out lines in inactive branches. Unknown identifiers evaluate to 0, as in C.
// Function-like macros are not expanded.
class CConditionals {
public:
    CConditionals();

    void addDefinesFromFile(const QString &filepath);
    void define(const QString &name, const QString &expression);
    void undefine(const QString &name);
    bool isDefined(const QString &name) const { return m_expressions.contains(name); }
    QString expression(const QString &name) const { return m_expressions.value(name); }

    long long evaluate(const QString &expression);
    long long value(const QString &name) { return evaluate(name); }

    // Returns the lines of the file that are in active branches. Directives themselves are removed;
    // #define / #undef in active branches are applied.
    QStringList activeLines(const QString &filepath);
    QStringList activeLines(const QStringList &lines);

private:
    QHash<QString, QString> m_expressions;
    QHash<QString, long long> m_cache;
    QSet<QString> m_evaluating;

    long long evaluateIdentifier(const QString &name);
};

#endif // CCONDITIONALS_H
