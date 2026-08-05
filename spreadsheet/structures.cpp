#include "common.h"

#include <cctype>
#include <sstream>
#include <algorithm>

const int LETTERS = 26;
const int MAX_POSITION_LENGTH = 17;
const int MAX_POS_LETTER_COUNT = 3;

const Position Position::NONE = {-1, -1};

// Сравнение позиций
bool Position::operator==(Position rhs) const {
    return row == rhs.row && col == rhs.col;
}

// Лексикографическое сравнение позиций
bool Position::operator<(Position rhs) const {
    return std::tie(row, col) < std::tie(rhs.row, rhs.col);
}

// Валидность позиции
bool Position::IsValid() const {
    return row >= 0 && col >= 0 && row < MAX_ROWS && col < MAX_COLS;
}

// Сравнение областей
bool Size::operator==(Size rhs) const {
    return cols == rhs.cols && rows == rhs.rows;
}

// Преобразование позиции в строку
std::string Position::ToString() const {
    // Если позиция невалидна, метод должен вернуть пустую строку
    if (!IsValid()) return "";

    // Конвертация колонки
    std::string col_str;
    col_str.reserve(MAX_POS_LETTER_COUNT);
    int c = col + 1;
    while(c > 0) {
        --c;
        unsigned char letter = static_cast<unsigned char>('A' + c % 26);
        col_str.push_back(letter);
        c /= 26;
    }
    std::reverse(col_str.begin(), col_str.end());

    // Конвертация ряда
    std::string row_str = std::to_string(row + 1);
    return col_str + row_str;
}

// Преобразование строки в позицию
Position Position::FromString(std::string_view str) {
    // Пустая строка или превышен лимит длины
    if (str.size() == 0 || str.size() > MAX_POSITION_LENGTH) {
        return Position::NONE;
    }

    // Ищем первую цифру - начало номера ряда
    auto it = std::find_if(str.begin(), str.end(),
        [](unsigned char c) { return std::isdigit(c); });

    // Если цифр нет или первая цифра на позиции 0
    if (it == str.begin() || it == str.end()) return Position::NONE;

    // Если превышен лимит знаков на колонку
    const size_t col_len = std::distance(str.begin(), it);
    if (col_len == 0 || col_len > MAX_POS_LETTER_COUNT) return Position::NONE;

    Position res {};

    // Парсинг колонки
    std::string_view col_part(str.data(), col_len);
    for (size_t i = 0; i < col_len; ++i) {
        unsigned char c = static_cast<unsigned char>(str[i]);
        if (c < 'A' || c > 'Z') return Position::NONE;
        res.col = res.col * 26 + (c - 'A' + 1);
    }
    --res.col;

    // Парсинг ряда
    std::string_view row_part(it, str.end() - it);
    for (size_t i = col_len; i < str.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(str[i]);
        if (c < '0' || c > '9') return Position::NONE;
        res.row = res.row * 10 + (c - '0');
    }
    --res.row;

    return res.IsValid() ? res : Position::NONE;
}

FormulaError::FormulaError(Category category)
    : category_(category) {}

FormulaError::Category FormulaError::GetCategory() const {
    return category_;
}

bool FormulaError::operator==(FormulaError rhs) const {
    return category_ == rhs.category_;
}

std::string_view FormulaError::ToString() const {
    switch (category_) {
        case Category::Arithmetic: return "#ARITHM!";
        case Category::Ref:        return "#REF!";
        case Category::Value:      return "#VALUE!";
    }
    return "#UNDEFINED_FORMULA_ERROR!";
}

std::ostream& operator<<(std::ostream& output, FormulaError fe) {
    return output << fe.ToString();
}