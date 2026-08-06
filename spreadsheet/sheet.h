#pragma once

#include "common.h"
#include "cell.h"

#include <functional>
#include <memory>
#include <vector>
#include <unordered_map>
#include <unordered_set>

class Sheet : public SheetInterface {
public:
    ~Sheet();

    // Методы доступа к ячейкам:
    void SetCell(Position pos, std::string text) override;
    const CellInterface* GetCell(Position pos) const override;
    CellInterface* GetCell(Position pos) override;

    // Утилиты:
    void ClearCell(Position pos) override;
    Size GetPrintableSize() const override;
    void PrintValues(std::ostream& output) const override;
    void PrintTexts(std::ostream& output) const override;

private:
    // Границы печатной области
    Size bounding_box_ {-1, -1};

    // Карта ячеек
    mutable std::unordered_map<Position, std::unique_ptr<Cell>> cells_;

    // Граф зависимостей:
    // Списки ячеек, на которые ссылается ячейка (прямые зависимости)
    std::unordered_map<Position, std::vector<Position>> referenced_; 
    // Списки ячеек, которые ссылаются на ячейку (обратные зависимости)
    std::unordered_map<Position, std::unordered_set<Position>> dependents_;

    // Обработка зависимостей:
    const std::vector<Position>* GetCellReferenced_(Position pos) const;
    const std::unordered_set<Position>* GetCellDependents_(Position pos) const;
    std::unordered_set<Position>* GetCellDependents_(Position pos);

    bool ValidateCellDependents_(Position pos, const std::vector<Position>& new_refs) const;
    void InvalidateCellDependents_(Position pos);
    void RemoveCellDependents_(Position pos);
    void AddCellDependents_(Position pos, const std::vector<Position>& new_refs);

    // Вспомогательные методы:
    bool ValidateCellPosition_(Position pos) const;
    bool ValidateCellsPositions_(const std::vector<Position>& positions) const;
    Cell* FindCellRAWPtr_(Position pos) const;
    
    enum PrintMode { VALUES, TEXTS };
    void Print_(std::ostream& output, PrintMode mode) const;

    enum RecalculateBoundingBoxMode { SET, CLEAR };
    void RecalculateBoundingBox_(Position pos, RecalculateBoundingBoxMode mode);
};
