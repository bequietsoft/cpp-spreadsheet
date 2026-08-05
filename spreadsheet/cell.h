#pragma once

#include "common.h"
#include "formula.h"

class Cell : public CellInterface {
public:
    explicit Cell(const SheetInterface& sheet) 
        : type_(Type::Empty), sheet_(sheet), cell_(std::make_unique<EmptyCell>()) {}

    ~Cell() override = default;

    void Set(std::string text);
    void InvalidateCache();

    CellInterface::Value GetValue() const override;
    std::string GetText() const override;
    std::vector<Position> GetReferencedCells() const override;

    enum Type { Empty, Text, Formula };
    Cell::Type GetType() const;

private:
    struct EmptyCell {
        explicit EmptyCell() {}
    };

    struct TextCell : EmptyCell {
        explicit TextCell(std::string text) : text_(std::move(text)) {}
        std::string text_;
    };

    struct FormulaCell : EmptyCell {
        explicit FormulaCell(std::unique_ptr<FormulaInterface> formula)
            : formula_(std::move(formula)), is_cached_(false) {}

        std::unique_ptr<FormulaInterface> formula_;
        FormulaInterface::Value cached_value_; 
        bool is_cached_;
    };
    
    Type type_;
    const SheetInterface& sheet_;
    std::unique_ptr<EmptyCell> cell_;
};
