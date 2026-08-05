#include "formula.h"

#include "FormulaAST.h"

#include <algorithm>
#include <cassert>
#include <cctype>
#include <sstream>

using namespace std::literals;

namespace {
class Formula : public FormulaInterface {
public:
    explicit Formula(std::string expression) 
        : ast_(ParseFormulaAST(std::move(expression))) {}

    Value Evaluate(const SheetInterface& sheet) const override {
        try {
            double value = ast_.Execute(sheet);
            return value;
        } catch (const FormulaError& fe) {
            return fe;
        }
    }

    std::string GetExpression() const override {
        std::ostringstream out;
        ast_.PrintFormula(out);
        return out.str();
    }

    std::vector<Position> GetReferencedCells() const override {
        // Собираем исходящие зависисмости из формулы    
        const auto& ast_refs = ast_.GetCells();
        std::vector<Position> cells;
        cells.reserve(std::distance(ast_refs.begin(), ast_refs.end()));
        for (const auto& ref : ast_refs) {
            cells.push_back(ref);
        }

        // Сортировка и удаление дубликатов
        std::sort(cells.begin(), cells.end());
        auto last = std::unique(cells.begin(), cells.end());
        cells.erase(last, cells.end());

        return cells;
    }

private:
    FormulaAST ast_;
};
}  // namespace

// Парсит переданное выражение и возвращает объект формулы.
// Бросает FormulaException в случае, если формула синтаксически некорректна.
std::unique_ptr<FormulaInterface> ParseFormula(std::string expression) {
    try {
        return std::make_unique<Formula>(std::move(expression));
    } catch (const ParsingError& pe) {
        // Проброс ParsingError в FormulaException
        throw FormulaException(pe.what());
    }
}