#include "cconditionals.h"

#include <QFile>
#include <QRegularExpression>
#include <QStack>
#include <QTextStream>
#include <functional>

namespace {

// Recursive descent evaluator over a token list.
class ExpressionParser {
public:
    ExpressionParser(const QStringList &tokens, CConditionals *defines, const std::function<long long(const QString&)> &lookup,
                     const std::function<bool(const QString&)> &isDefined)
        : tokens(tokens), lookup(lookup), isDefined(isDefined) { Q_UNUSED(defines); }

    long long parse() { return ternary(); }

private:
    const QStringList &tokens;
    int pos = 0;
    std::function<long long(const QString&)> lookup;
    std::function<bool(const QString&)> isDefined;

    QString peek() const { return pos < tokens.length() ? tokens.at(pos) : QString(); }
    QString next() { return pos < tokens.length() ? tokens.at(pos++) : QString(); }
    bool accept(const QString &token) {
        if (peek() == token) { pos++; return true; }
        return false;
    }

    long long ternary() {
        long long cond = logicalOr();
        if (accept("?")) {
            long long a = ternary();
            accept(":");
            long long b = ternary();
            return cond ? a : b;
        }
        return cond;
    }
    long long logicalOr() {
        long long v = logicalAnd();
        while (accept("||")) { long long r = logicalAnd(); v = (v || r); }
        return v;
    }
    long long logicalAnd() {
        long long v = bitOr();
        while (accept("&&")) { long long r = bitOr(); v = (v && r); }
        return v;
    }
    long long bitOr() {
        long long v = bitXor();
        while (accept("|")) v |= bitXor();
        return v;
    }
    long long bitXor() {
        long long v = bitAnd();
        while (accept("^")) v ^= bitAnd();
        return v;
    }
    long long bitAnd() {
        long long v = equality();
        while (accept("&")) v &= equality();
        return v;
    }
    long long equality() {
        long long v = relational();
        for (;;) {
            if (accept("==")) v = (v == relational());
            else if (accept("!=")) v = (v != relational());
            else return v;
        }
    }
    long long relational() {
        long long v = shift();
        for (;;) {
            if (accept(">=")) v = (v >= shift());
            else if (accept("<=")) v = (v <= shift());
            else if (accept(">")) v = (v > shift());
            else if (accept("<")) v = (v < shift());
            else return v;
        }
    }
    long long shift() {
        long long v = additive();
        for (;;) {
            if (accept("<<")) v <<= additive();
            else if (accept(">>")) v >>= additive();
            else return v;
        }
    }
    long long additive() {
        long long v = multiplicative();
        for (;;) {
            if (accept("+")) v += multiplicative();
            else if (accept("-")) v -= multiplicative();
            else return v;
        }
    }
    long long multiplicative() {
        long long v = unary();
        for (;;) {
            if (accept("*")) v *= unary();
            else if (accept("/")) { long long d = unary(); v = d ? v / d : 0; }
            else if (accept("%")) { long long d = unary(); v = d ? v % d : 0; }
            else return v;
        }
    }
    long long unary() {
        if (accept("!")) return !unary();
        if (accept("-")) return -unary();
        if (accept("+")) return unary();
        if (accept("~")) return ~unary();
        return primary();
    }
    long long primary() {
        const QString token = next();
        if (token.isEmpty())
            return 0;
        if (token == "(") {
            long long v = ternary();
            accept(")");
            return v;
        }
        if (token == "defined") {
            bool paren = accept("(");
            const QString name = next();
            if (paren) accept(")");
            return isDefined(name) ? 1 : 0;
        }
        if (token.at(0).isDigit()) {
            QString digits = token;
            while (!digits.isEmpty() && QString("uUlL").contains(digits.back()))
                digits.chop(1);
            bool ok;
            long long v = digits.toLongLong(&ok, 0);
            return ok ? v : 0;
        }
        if (token.at(0).isLetter() || token.at(0) == '_') {
            if (peek() == "(") {
                // Function-like macro call: not supported, skip its arguments.
                int depth = 0;
                do {
                    const QString t = next();
                    if (t == "(") depth++;
                    else if (t == ")") depth--;
                    else if (t.isEmpty()) break;
                } while (depth > 0);
                return 0;
            }
            return lookup(token);
        }
        return 0;
    }
};

QStringList tokenize(const QString &expression) {
    static const QRegularExpression re("0[xX][0-9a-fA-F]+[uUlL]*|\\d+[uUlL]*|\\w+|&&|\\|\\||==|!=|>=|<=|<<|>>|[-+*/%<>!()~&|^?:,]");
    QStringList tokens;
    auto it = re.globalMatch(expression);
    while (it.hasNext())
        tokens.append(it.next().captured(0));
    return tokens;
}

QString stripComments(QString text) {
    static const QRegularExpression blockComment("/\\*.*?\\*/");
    text.remove(blockComment);
    int lineComment = text.indexOf("//");
    if (lineComment >= 0)
        text.truncate(lineComment);
    return text.trimmed();
}

} // namespace

CConditionals::CConditionals() {
    define("TRUE", "1");
    define("FALSE", "0");
}

void CConditionals::define(const QString &name, const QString &expression) {
    m_expressions.insert(name, expression);
    m_cache.clear();
}

void CConditionals::undefine(const QString &name) {
    m_expressions.remove(name);
    m_cache.clear();
}

void CConditionals::addDefinesFromFile(const QString &filepath) {
    activeLines(filepath); // Applies the #defines in active branches as a side effect
}

long long CConditionals::evaluateIdentifier(const QString &name) {
    auto cached = m_cache.constFind(name);
    if (cached != m_cache.constEnd())
        return cached.value();
    if (!m_expressions.contains(name) || m_evaluating.contains(name))
        return 0; // Unknown (or self-referential) identifiers are 0
    m_evaluating.insert(name);
    long long v = evaluate(m_expressions.value(name));
    m_evaluating.remove(name);
    m_cache.insert(name, v);
    return v;
}

long long CConditionals::evaluate(const QString &expression) {
    const QStringList tokens = tokenize(stripComments(expression));
    ExpressionParser parser(tokens, this,
                            [this](const QString &name) { return evaluateIdentifier(name); },
                            [this](const QString &name) { return isDefined(name); });
    return parser.parse();
}

QStringList CConditionals::activeLines(const QString &filepath) {
    QFile file(filepath);
    if (!file.open(QIODevice::ReadOnly))
        return QStringList();
    QStringList lines;
    QTextStream in(&file);
    while (!in.atEnd())
        lines.append(in.readLine());
    return activeLines(lines);
}

QStringList CConditionals::activeLines(const QStringList &lines) {
    struct Branch {
        bool parentActive;
        bool taken;   // Some branch of this #if chain has already been active
        bool active;
    };
    QStack<Branch> stack;
    bool active = true;

    static const QRegularExpression directiveRe("^\\s*#\\s*(\\w+)\\s*(.*)$");
    static const QRegularExpression defineRe("^(\\w+)(?:\\s+(.*))?$");

    QStringList result;
    for (int i = 0; i < lines.length(); i++) {
        QString line = lines.at(i);
        auto match = directiveRe.match(line);
        if (!match.hasMatch()) {
            if (active)
                result.append(line);
            continue;
        }

        // Join continuation lines
        while (line.endsWith('\\') && i + 1 < lines.length()) {
            line.chop(1);
            line += " " + lines.at(++i);
            match = directiveRe.match(line);
        }
        const QString directive = match.captured(1);
        const QString rest = stripComments(match.captured(2));

        if (directive == "if" || directive == "ifdef" || directive == "ifndef") {
            bool cond = false;
            if (active) {
                if (directive == "if") cond = evaluate(rest) != 0;
                else if (directive == "ifdef") cond = isDefined(rest.section(QRegularExpression("\\s+"), 0, 0));
                else cond = !isDefined(rest.section(QRegularExpression("\\s+"), 0, 0));
            }
            stack.push({active, cond, active && cond});
            active = active && cond;
        } else if (directive == "elif") {
            if (stack.isEmpty()) continue;
            Branch &b = stack.top();
            bool cond = b.parentActive && !b.taken && evaluate(rest) != 0;
            b.active = cond;
            b.taken = b.taken || cond;
            active = cond;
        } else if (directive == "else") {
            if (stack.isEmpty()) continue;
            Branch &b = stack.top();
            b.active = b.parentActive && !b.taken;
            b.taken = true;
            active = b.active;
        } else if (directive == "endif") {
            if (stack.isEmpty()) continue;
            active = stack.pop().parentActive;
        } else if (active && directive == "define") {
            auto defineMatch = defineRe.match(rest);
            // Skip function-like macros ("#define FOO(x) ...")
            if (defineMatch.hasMatch() && !match.captured(2).trimmed().mid(defineMatch.captured(1).length()).startsWith('('))
                define(defineMatch.captured(1), defineMatch.captured(2).trimmed());
        } else if (active && directive == "undef") {
            undefine(rest.trimmed());
        }
    }
    return result;
}
