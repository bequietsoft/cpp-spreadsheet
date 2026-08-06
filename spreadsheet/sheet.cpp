#include "sheet.h"

#include "cell.h"
#include "common.h"

#include <algorithm>
#include <functional>
#include <stack>
#include <iomanip>

using namespace std::literals;

Sheet::~Sheet() {}

// Методы доступа к ячейкам:

void Sheet::SetCell(Position pos, std::string text) {
    ValidateCellPosition_(pos);
    RemoveCellDependents_(pos);

    bool is_formula_text = text.size() > 1 && text[0] == FORMULA_SIGN;
    if (is_formula_text) {
        auto parsed = ParseFormula(text.substr(1));
        auto new_refs = parsed->GetReferencedCells();

        ValidateCellsPositions_(new_refs);

        if (!ValidateCellDependents_(pos, new_refs)) {
            throw CircularDependencyException("Formula has circular references"); 
        }

        AddCellDependents_(pos, new_refs);
    }
    
    cells_[pos] = std::make_unique<Cell>(*this);
    cells_[pos]->Set(std::move(text));

    InvalidateCellDependents_(pos);
    RecalculateBoundingBox_(pos, RecalculateBoundingBoxMode::SET);
}

const CellInterface* Sheet::GetCell(Position pos) const {
    ValidateCellPosition_(pos);
    return FindCellRAWPtr_(pos); 
}

CellInterface* Sheet::GetCell(Position pos) {
    ValidateCellPosition_(pos);
    return FindCellRAWPtr_(pos); 
}

// Утилиты:

void Sheet::ClearCell(Position pos) {
    ValidateCellPosition_(pos);
    InvalidateCellDependents_(pos);

    auto cell = FindCellRAWPtr_(pos);
    if (cell) cells_[pos] = nullptr;

    RecalculateBoundingBox_(pos, RecalculateBoundingBoxMode::CLEAR);
}

Size Sheet::GetPrintableSize() const {
    return {
        (bounding_box_.rows == -1 ? 0 : bounding_box_.rows + 1),
        (bounding_box_.cols == -1 ? 0 : bounding_box_.cols + 1)
    };
}

void Sheet::PrintValues(std::ostream& output) const {
    Print_(output, PrintMode::VALUES);
}

void Sheet::PrintTexts(std::ostream& output) const {
    Print_(output, PrintMode::TEXTS);
}

// Обработка зависимостей:

const std::vector<Position>* Sheet::GetCellReferenced_(Position pos) const {
    auto it = referenced_.find(pos);
    return it == referenced_.end() ? nullptr : &it->second;
}

const std::unordered_set<Position>* Sheet::GetCellDependents_(Position pos) const {
    auto it = dependents_.find(pos);
    return it == dependents_.end() ? nullptr : &it->second;
}

std::unordered_set<Position>* Sheet::GetCellDependents_(Position pos) {
    auto it = dependents_.find(pos);
    return it == dependents_.end() ? nullptr : &it->second;
}

bool Sheet::ValidateCellDependents_(Position pos, const std::vector<Position>& new_refs) const {
    // вершины, которые уже полностью обработаны (из них всё проверено)
    std::unordered_set<Position> visited;
    // вершины, находящиеся на текущем пути поиска (чтобы поймать цикл)
    std::unordered_set<Position> in_stack;

    std::stack<Position> st;
    st.push(pos);
    in_stack.insert(pos);

    while (!st.empty()) {
        Position curr = st.top();

        // Если curr уже полностью обработан просто убираем из стека
        if (visited.count(curr)) {
            st.pop();
            in_stack.erase(curr);
            continue;
        }

        // Проверяем, есть ли у curr прямые ссылки (на кого она ссылается)
        const std::vector<Position>* refs = nullptr;
        if (curr == pos) {
            // Для самой проверяемой ячейки используем новые ссылки, которые мы хотим установить
            refs = &new_refs;
        } else {
            // Для остальных ячеек берём из графа зависимостей
            refs = GetCellReferenced_(curr);
        }

        if (!refs || refs->empty()) {
            // У этой вершины нет исходящих рёбер - помечаем как обработанную и убираем
            visited.insert(curr);
            st.pop();
            in_stack.erase(curr);
            continue;
        }

        bool all_children_visited = true;
        for (const auto& next : *refs) {
            if (next == pos) {
                // Нашли путь обратно к pos - цикл!
                return false;
            }

            if (!visited.count(next)) {
                all_children_visited = false;
                if (!in_stack.count(next)) {
                    // next ещё не на пути - добавляем в стек
                    st.push(next);
                    in_stack.insert(next);
                    break; // идём вглубь по первой ещё не посещённой ссылке
                }
                // Если next уже в in_stack, это тоже цикл, 
                // но мы его поймаем, когда дойдём до next
            }
        }

        if (all_children_visited) {
            // Все дети обработаны - помечаем curr как полностью обработанную
            visited.insert(curr);
            st.pop();
            in_stack.erase(curr);
        }
    }

    return true;
}

void Sheet::InvalidateCellDependents_(Position pos) {
    auto deps = GetCellDependents_(pos);
    if (!deps) return;

    for (const Position& dep_pos : *deps) {
        auto dep_cell = FindCellRAWPtr_(dep_pos);
        if (dep_cell) dep_cell->InvalidateCache();
    }
}

void Sheet::RemoveCellDependents_(Position pos) {
    InvalidateCellDependents_(pos);

    auto refs = GetCellReferenced_(pos);
    if (!refs) return;
    for (const Position& ref_pos : *refs) {
        if (!GetCellDependents_(ref_pos)) return;
        dependents_[ref_pos].erase(pos); 
    }
}

void Sheet::AddCellDependents_(Position pos, const std::vector<Position>& new_refs) {
    if (new_refs.empty()) {
        referenced_.erase(pos);
        return;
    }

    referenced_[pos] = new_refs;

    for (const auto& ref_pos : new_refs) {
        dependents_[ref_pos].insert(pos); 

        auto ref_cell = FindCellRAWPtr_(ref_pos);
        if (!ref_cell) {
            cells_[ref_pos] = std::make_unique<Cell>(*this);
        }
    }
}

// Вспомогательные методы:

bool Sheet::ValidateCellPosition_(Position pos) const {
    if (!pos.IsValid()) {
        throw InvalidPositionException("Invalid position");
    }
    return true;
}

bool Sheet::ValidateCellsPositions_(const std::vector<Position>& positions) const {
    for (const auto& pos : positions) {
        if (!ValidateCellPosition_(pos)) return false;
    }
    return true;
}

Cell* Sheet::FindCellRAWPtr_(Position pos) const {
    auto it = cells_.find(pos);
    return it == cells_.end() ? nullptr : it->second.get();
}

void Sheet::Print_(std::ostream& output, PrintMode mode) const {
    const Size ps = GetPrintableSize();

    for (int row = 0; row < ps.rows; ++row) {
        for (int col = 0; col < ps.cols; ++col) {
            if (col > 0) output << '\t';

            auto cell = FindCellRAWPtr_({row, col});
            if (!cell) continue;
                
            auto type = cell->GetType();
            if (type == Cell::Type::Empty) continue;
            
            if (mode == PrintMode::VALUES) {
                auto value = cell->GetValue();
                std::visit([&](const auto& v) { output << v; }, value);
            } 

            if (mode == PrintMode::TEXTS) {
                output << cell->GetText();
            }
        }
        output << '\n';
    }
}


void Sheet::RecalculateBoundingBox_(Position pos, RecalculateBoundingBoxMode mode) {
    if (mode == RecalculateBoundingBoxMode::SET) {
        if (pos.row > bounding_box_.rows) bounding_box_.rows = pos.row;
        if (pos.col > bounding_box_.cols) bounding_box_.cols = pos.col;
        return;
    }

    if (mode == RecalculateBoundingBoxMode::CLEAR) {
        if (pos.row != bounding_box_.rows && pos.col != bounding_box_.cols) return;
        // Полный пересчет границ печатной области
        bounding_box_ = {-1, -1};
        for (const auto& [pos, cell_uptr] : cells_) {
            if (!cell_uptr) continue;
            if (cell_uptr.get()->GetText() == "") continue;

            bounding_box_.rows = std::max(bounding_box_.rows, pos.row);
            bounding_box_.cols = std::max(bounding_box_.cols, pos.col);
        }
    }
}

// Свободная функция-фабрика:

std::unique_ptr<SheetInterface> CreateSheet() {
    return std::make_unique<Sheet>();
}
