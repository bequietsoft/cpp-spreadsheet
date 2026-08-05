#include "cell.h"
#include "formula.h"

#include <memory>
#include <utility>
#include <stdexcept>
#include <string>

namespace cell_utils {
std::string RemoveEscapeSign(const std::string& text) {
    if (text != "" && text[0] == ESCAPE_SIGN) {
        return text.substr(1);
    }
    return text;
}

CellInterface::Value ConvertFormulaValue(FormulaInterface::Value value) {
    return std::visit([](const auto& v) -> CellInterface::Value {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, double>) {
            return CellInterface::Value(v);
        } else if constexpr (std::is_same_v<T, FormulaError>) {
            return CellInterface::Value(v);
        }
        throw std::runtime_error("Unexpected formula result type");
    }, value);
}
} // namespace

void Cell::Set(std::string text) {
    // Пустая ячейка
    if (text == "") {
        cell_ = std::make_unique<EmptyCell>();
        type_ = Type::Empty;
        return;
    }

    // Формула
    bool is_formula_text = text.size() > 1 && text[0] == FORMULA_SIGN;
    if (is_formula_text) {
        try {
            auto parsed = ParseFormula(text.substr(1)); 
            cell_ = std::make_unique<FormulaCell>(std::move(parsed));
            type_ = Type::Formula;
        } catch (...) {
            throw FormulaException("Cell::Set Invalid formula syntax");
        }
        return;
    }

    // Текст
    cell_ = std::make_unique<TextCell>(std::move(text));
    type_ = Type::Text;
}

void Cell::InvalidateCache() {
    if (!cell_) return;

    if (type_ == Type::Formula) {
        auto* formula_cell = static_cast<FormulaCell*>(cell_.get());
        formula_cell->is_cached_ = false;
    }
}

CellInterface::Value Cell::GetValue() const {
    if (!cell_) return 0.0;

    if (type_ == Type::Text) {
        auto* text_cell = static_cast<TextCell*>(cell_.get());
        auto text_value = cell_utils::RemoveEscapeSign(text_cell->text_);
        return CellInterface::Value(text_value);
    }

    if (type_ == Type::Formula) {
        auto* formula_cell = static_cast<FormulaCell*>(cell_.get());
        FormulaInterface::Value formula_value;
        if (formula_cell->is_cached_)
            formula_value = formula_cell->cached_value_;
        else {
            formula_value = formula_cell->formula_->Evaluate(sheet_);
            formula_cell->cached_value_ = formula_value;
            formula_cell->is_cached_ = true;
        }
        return cell_utils::ConvertFormulaValue(formula_value);
    }

    return 0.0;
}

std::string Cell::GetText() const {
    if (!cell_) return "";

    if (type_ == Type::Text) {
        auto* text_cell = static_cast<TextCell*>(cell_.get());
        return text_cell->text_;
    }

    if (type_ == Type::Formula) {
        auto* formula_cell = static_cast<FormulaCell*>(cell_.get());
        return "=" + formula_cell->formula_->GetExpression();
    }

    return "";
}

std::vector<Position> Cell::GetReferencedCells() const {
    if (!cell_) return {};

    if (type_ == Type::Formula) {
        auto* formula_cell = static_cast<FormulaCell*>(cell_.get());
        if (!formula_cell->formula_) return {};
        return formula_cell->formula_->GetReferencedCells();
    }

    return {};
}

Cell::Type Cell::GetType() const {
    return type_;
}
