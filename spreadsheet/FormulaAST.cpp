#include "FormulaAST.h"

#include "FormulaBaseListener.h"
#include "FormulaLexer.h"
#include "FormulaParser.h"

#include <cassert>
#include <cmath>
#include <memory>
#include <optional>
#include <sstream>
#include <charconv>

namespace ASTImpl {

enum ExprPrecedence {
    EP_ADD,
    EP_SUB,
    EP_MUL,
    EP_DIV,
    EP_UNARY,
    EP_ATOM,
    EP_END,
};

enum PrecedenceRule {
    PR_NONE = 0b00,
    PR_LEFT = 0b01,
    PR_RIGHT = 0b10,
    PR_BOTH = PR_LEFT | PR_RIGHT,
};

constexpr PrecedenceRule PRECEDENCE_RULES[EP_END][EP_END] = {
    /* EP_ADD */ {PR_NONE, PR_NONE, PR_NONE, PR_NONE, PR_NONE, PR_NONE},
    /* EP_SUB */ {PR_RIGHT, PR_RIGHT, PR_NONE, PR_NONE, PR_NONE, PR_NONE},
    /* EP_MUL */ {PR_BOTH, PR_BOTH, PR_NONE, PR_NONE, PR_NONE, PR_NONE},
    /* EP_DIV */ {PR_BOTH, PR_BOTH, PR_RIGHT, PR_RIGHT, PR_NONE, PR_NONE},
    /* EP_UNARY */ {PR_BOTH, PR_BOTH, PR_NONE, PR_NONE, PR_NONE, PR_NONE},
    /* EP_ATOM */ {PR_NONE, PR_NONE, PR_NONE, PR_NONE, PR_NONE, PR_NONE},
};

class Expr {
public:
    virtual ~Expr() = default;
    virtual void Print(std::ostream& out) const = 0;
    virtual void DoPrintFormula(std::ostream& out, ExprPrecedence precedence) const = 0;
    virtual double Evaluate(const SheetInterface& sheet) const = 0;

    virtual ExprPrecedence GetPrecedence() const = 0;

    void PrintFormula(std::ostream& out, ExprPrecedence parent_precedence,
        bool right_child = false) const 
    {
        auto precedence = GetPrecedence();
        auto mask = right_child ? PR_RIGHT : PR_LEFT;
        bool parens_needed = PRECEDENCE_RULES[parent_precedence][precedence] & mask;
        if (parens_needed) {
            out << '(';
        }

        DoPrintFormula(out, precedence);

        if (parens_needed) {
            out << ')';
        }
    }
};

namespace {
class BinaryOpExpr final : public Expr {
public:
    enum Type : char {
        Add = '+',
        Subtract = '-',
        Multiply = '*',
        Divide = '/',
    };

public:
    explicit BinaryOpExpr(Type type, std::unique_ptr<Expr> lhs, std::unique_ptr<Expr> rhs)
        : type_(type), lhs_(std::move(lhs)), rhs_(std::move(rhs)) {}

    void Print(std::ostream& out) const override {
        out << '(' << static_cast<char>(type_) << ' ';
        lhs_->Print(out);
        out << ' ';
        rhs_->Print(out);
        out << ')';
    }

    void DoPrintFormula(std::ostream& out, ExprPrecedence precedence) const override {
        lhs_->PrintFormula(out, precedence);
        out << static_cast<char>(type_);
        rhs_->PrintFormula(out, precedence, /* right_child = */ true);
    }

    ExprPrecedence GetPrecedence() const override {
        switch (type_) {
            case Add:
                return EP_ADD;
            case Subtract:
                return EP_SUB;
            case Multiply:
                return EP_MUL;
            case Divide:
                return EP_DIV;
            default:
                // Ветка недостижима, но нужна компилятору
                assert(false);
                return static_cast<ExprPrecedence>(INT_MAX);
        }
    }

    double Evaluate(const SheetInterface& sheet) const override {
        const double lhs_val = lhs_->Evaluate(sheet);
        const double rhs_val = rhs_->Evaluate(sheet);

        // Деление на ноль запрещено
        if (type_== Divide && rhs_val == 0.0) {
            throw FormulaError(FormulaError::Category::Arithmetic);
        }

        double res;
        switch (type_) {
            case Add:      res = lhs_val + rhs_val; break;
            case Subtract: res = lhs_val - rhs_val; break;
            case Multiply: res = lhs_val * rhs_val; break;
            case Divide:   res = lhs_val / rhs_val; break; 
            default: 
                throw FormulaError(FormulaError::Category::Arithmetic);
        }

        if (!std::isfinite(res)) {
            throw FormulaError(FormulaError::Category::Arithmetic);
        }

        return res;
    }

private:
    Type type_;
    std::unique_ptr<Expr> lhs_;
    std::unique_ptr<Expr> rhs_;
};

class UnaryOpExpr final : public Expr {
public:
    enum Type : char {
        UnaryPlus = '+',
        UnaryMinus = '-',
    };

public:
    explicit UnaryOpExpr(Type type, std::unique_ptr<Expr> operand)
        : type_(type), operand_(std::move(operand)) {}

    void Print(std::ostream& out) const override {
        out << '(' << static_cast<char>(type_) << ' ';
        operand_->Print(out);
        out << ')';
    }

    void DoPrintFormula(std::ostream& out, ExprPrecedence precedence) const override {
        out << static_cast<char>(type_);
        operand_->PrintFormula(out, precedence);
    }

    ExprPrecedence GetPrecedence() const override {
        return EP_UNARY;
    }

    double Evaluate(const SheetInterface& sheet) const override {
        const double val = operand_->Evaluate(sheet);

        double res;
        switch (type_) {
            case UnaryPlus:  res = +val; break;
            case UnaryMinus: res = -val; break;
            default:
               throw FormulaError(FormulaError::Category::Arithmetic);
        }

        if (!std::isfinite(res)) {
            throw FormulaError(FormulaError::Category::Arithmetic);
        }
        return res;
    }

private:
    Type type_;
    std::unique_ptr<Expr> operand_;
};

class NumberExpr final : public Expr {
public:
    explicit NumberExpr(double value) : value_(value) {}

    void Print(std::ostream& out) const override {
        out << value_;
    }

    void DoPrintFormula(std::ostream& out, ExprPrecedence /* precedence */) const override {
        out << value_;
    }

    ExprPrecedence GetPrecedence() const override {
        return EP_ATOM;
    }

    double Evaluate(const SheetInterface& sheet) const override {
        return value_;
    }

private:
    double value_;
};

class CellExpr final : public Expr {
public:
    explicit CellExpr(const Position pos) : pos_(std::move(pos)) {}

    void Print(std::ostream& out) const override {
        if (!pos_.IsValid()) {
            out << FormulaError::Category::Ref;
        } else {
            out << pos_.ToString();
        }
    }

    void DoPrintFormula(std::ostream& out, ExprPrecedence /* precedence */) const override {
        Print(out);
    }

    ExprPrecedence GetPrecedence() const override {
        return EP_ATOM;
    }

    double Evaluate(const SheetInterface& sheet) const override {
        const CellInterface* cell = sheet.GetCell(pos_);
        if (!cell) return 0.0;

        auto value = cell->GetValue();
        if (std::holds_alternative<double>(value)) {
            return std::get<double>(value);
        }
        if (std::holds_alternative<FormulaError>(value)) {
            throw std::get<FormulaError>(value);
        }
        if (std::holds_alternative<std::string>(value)) {
            const std::string& text = std::get<std::string>(value);

            if (text == "") return 0.0;
            
            double value;
            auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
            if (ec != std::errc() || ptr != text.data() + text.size()) {
                throw FormulaError(FormulaError::Category::Value);
            }

            return value;
        }

        throw FormulaError(FormulaError::Category::Value);
    }

private:
    const Position pos_; // Position* -> Position
};

class ParseASTListener final : public FormulaBaseListener {
public:
    std::unique_ptr<Expr> MoveRoot() {
        assert(args_.size() == 1);

        auto root = std::move(args_.front());
        args_.clear();

        return root;
    }

    std::forward_list<Position> MoveCells() {
        return std::move(cells_);
    }

public:
    void exitUnaryOp(FormulaParser::UnaryOpContext* ctx) override {
        assert(args_.size() >= 1);

        auto operand = std::move(args_.back());

        UnaryOpExpr::Type type;
        if (ctx->SUB()) {
            type = UnaryOpExpr::UnaryMinus;
        } else {
            assert(ctx->ADD() != nullptr);
            type = UnaryOpExpr::UnaryPlus;
        }

        auto node = std::make_unique<UnaryOpExpr>(type, std::move(operand));
        args_.back() = std::move(node);
    }

    void exitLiteral(FormulaParser::LiteralContext* ctx) override {
        double value = 0;
        auto value_str = ctx->NUMBER()->getSymbol()->getText();

        std::istringstream in(value_str);
        in >> value;
        if (!in) {
            throw ParsingError("Invalid number: " + value_str);
        }

        auto node = std::make_unique<NumberExpr>(value);
        args_.push_back(std::move(node));
    }

    void exitCell(FormulaParser::CellContext* ctx) override {
        auto value_str = ctx->CELL()->getSymbol()->getText();

        auto pos = Position::FromString(value_str);
        if (!pos.IsValid()) {
            throw FormulaException("Invalid position: " + value_str);
        }
        
        auto node = std::make_unique<CellExpr>(pos);
        args_.push_back(std::move(node));

        cells_.push_front(pos);
    }

    void exitBinaryOp(FormulaParser::BinaryOpContext* ctx) override {
        assert(args_.size() >= 2);

        auto rhs = std::move(args_.back());
        args_.pop_back();

        auto lhs = std::move(args_.back());

        BinaryOpExpr::Type type;
        if (ctx->ADD()) {
            type = BinaryOpExpr::Add;
        } else if (ctx->SUB()) {
            type = BinaryOpExpr::Subtract;
        } else if (ctx->MUL()) {
            type = BinaryOpExpr::Multiply;
        } else {
            assert(ctx->DIV() != nullptr);
            type = BinaryOpExpr::Divide;
        }

        auto node = std::make_unique<BinaryOpExpr>(type, std::move(lhs), std::move(rhs));
        args_.back() = std::move(node);
    }

    void visitErrorNode(antlr4::tree::ErrorNode* node) override {
        throw ParsingError("Error when parsing: " + node->getSymbol()->getText());
    }

private:
    std::vector<std::unique_ptr<Expr>> args_;
    std::forward_list<Position> cells_;
};

class LexerBailErrorListener : public antlr4::BaseErrorListener {
public:
    void syntaxError(
        antlr4::Recognizer*, // recognizer
        antlr4::Token*,      // offendingSymbol
        size_t,              // line
        size_t,              // charPositionInLine
        const std::string& msg,
        std::exception_ptr   // e
    ) override {
        bool DBG = false;
        if (DBG) std::cout << "  DBG: BailErrorListener::syntaxError()\n";

        throw ParsingError("Error when lexing: " + msg);
    }
};

class ParserErrorListener : public antlr4::BaseErrorListener {
public:
    void syntaxError(
        antlr4::Recognizer*,
        antlr4::Token*,
        size_t line,
        size_t charPositionInLine,
        const std::string& msg,
        std::exception_ptr
    ) override {
        throw ParsingError("Error when parsing: " + msg);
    }
};
}  // namespace
}  // namespace ASTImpl

FormulaAST ParseFormulaAST(std::istream& in) {
    using namespace antlr4;

    ANTLRInputStream input(in);

    FormulaLexer lexer(&input);
    ASTImpl::LexerBailErrorListener lexer_error_listener;
    lexer.removeErrorListeners();
    lexer.addErrorListener(&lexer_error_listener);

    CommonTokenStream tokens(&lexer);

    FormulaParser parser(&tokens);

    ASTImpl::ParserErrorListener parser_error_listener;
    parser.removeErrorListeners();
    parser.addErrorListener(&parser_error_listener);
    
    tree::ParseTree* tree = parser.main();
    ASTImpl::ParseASTListener listener;
    tree::ParseTreeWalker::DEFAULT.walk(&listener, tree);

    return FormulaAST(listener.MoveRoot(), listener.MoveCells());
}

FormulaAST ParseFormulaAST(const std::string& in_str) {
    std::istringstream in(in_str);
    return ParseFormulaAST(in);
}

void FormulaAST::Print(std::ostream& out) const {
    root_expr_->Print(out);
}

void FormulaAST::PrintCells(std::ostream& out) const {
    for (auto cell : cells_) {
        out << cell.ToString() << ' ';
    }
}

void FormulaAST::PrintFormula(std::ostream& out) const {
    root_expr_->PrintFormula(out, ASTImpl::EP_ATOM);
}

double FormulaAST::Execute(const SheetInterface& sheet) const {
    if (!root_expr_) {
        throw FormulaException("Empty formula AST handler");
    }
    return root_expr_->Evaluate(sheet);
}

FormulaAST::FormulaAST(std::unique_ptr<ASTImpl::Expr> root_expr, 
    std::forward_list<Position> cells)
    : root_expr_(std::move(root_expr)), cells_(std::move(cells)) {}

// *Деструктор вынесен наружу для работы с unique_ptr
FormulaAST::~FormulaAST() = default;