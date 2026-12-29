#include "MathGame.h"

#include <sstream>

namespace {
constexpr const char* SAVE_HEADER = "mathgame1";
constexpr MathGame::CellMask ALL_CELLS = (1 << MathGame::CELLS) - 1;

using Operation = MathGame::Operation;

struct LevelRules {
  int maxNumber;
  int emptyCells;
};
constexpr LevelRules RULES[MathGame::LEVELS] = {{20, 3}, {50, 4}, {99, 5}};

int countCells(const MathGame::CellMask mask) { return __builtin_popcount(mask); }
}  // namespace

MathGame::MathGame(const uint32_t seed) : randomState(seed == 0 ? 1 : seed) {
  for (int i = 0; i < LEVELS; ++i) makePuzzle(static_cast<Level>(i));
  selectFirstEmpty();
}

// Xorshift, so that puzzles can be repeated in tests.
uint32_t MathGame::random(const uint32_t limit) {
  randomState ^= randomState << 13;
  randomState ^= randomState >> 17;
  randomState ^= randomState << 5;
  return randomState % limit;
}

std::array<int, MathGame::SIZE> MathGame::getLineCells(const int line) {
  if (line < SIZE) return {line * SIZE, line * SIZE + 1, line * SIZE + 2};
  const int column = line - SIZE;
  return {column, column + SIZE, column + 2 * SIZE};
}

int MathGame::calculate(const int left, const Operation operation, const int right) {
  switch (operation) {
    case Operation::Add:
      return left + right;
    case Operation::Subtract:
      return left - right;
    case Operation::Multiply:
      return left * right;
  }
  return 0;
}

bool MathGame::isRight(const Puzzle& puzzle) {
  for (const uint8_t number : puzzle.solution) {
    if (number == 0 || number > MAX_NUMBER) return false;
  }
  for (int line = 0; line < LINES; ++line) {
    const auto cells = getLineCells(line);
    if (calculate(puzzle.solution[cells[0]], puzzle.operations[line], puzzle.solution[cells[1]]) !=
        puzzle.solution[cells[2]]) {
      return false;
    }
  }
  return true;
}

int MathGame::findLineFor(const int cell, const CellMask known) {
  for (int line = 0; line < LINES; ++line) {
    bool containsCell = false;
    int unknown = 0;
    for (const int other : getLineCells(line)) {
      containsCell = containsCell || other == cell;
      if (!has(known, other)) unknown++;
    }
    if (containsCell && unknown == 1 && !has(known, cell)) return line;
  }
  return -1;
}

bool MathGame::canWorkOut(CellMask known) {
  for (bool found = true; found;) {
    found = false;
    for (int cell = 0; cell < CELLS; ++cell) {
      if (findLineFor(cell, known) < 0) continue;
      known |= 1 << cell;
      found = true;
    }
  }
  return known == ALL_CELLS;
}

bool MathGame::isValid(const Puzzle& puzzle) { return isRight(puzzle) && canWorkOut(puzzle.given); }

void MathGame::makePuzzle(const Level forLevel) {
  const LevelRules& rules = RULES[static_cast<int>(forLevel)];
  Puzzle made;

  const bool multiply = forLevel == Level::Hard && random(2) == 0;
  bool fits = false;
  while (!fits) {
    if (multiply) {
      made.operations.fill(Operation::Multiply);
    } else if (forLevel == Level::Easy) {
      // One kind of sum for the rows and one for the columns.
      const bool subtractRows = random(3) == 0;
      const bool subtractColumns = !subtractRows && random(2) == 0;
      for (int line = 0; line < LINES; ++line) {
        const bool subtract = line < SIZE ? subtractRows : subtractColumns;
        made.operations[line] = subtract ? Operation::Subtract : Operation::Add;
      }
    } else {
      // Most mixtures cannot work in both directions; those are thrown away below.
      for (Operation& operation : made.operations) operation = random(2) == 0 ? Operation::Add : Operation::Subtract;
    }

    // The four numbers in the corner decide the rest.
    const auto pick = [&] { return static_cast<int>(multiply ? 2 + random(8) : 1 + random(rules.maxNumber - 1)); };
    std::array<int, CELLS> numbers{};
    for (const int cell : {0, 1, 3, 4}) numbers[cell] = pick();
    for (const int line : {0, 1, 3, 4, 5}) {
      const auto cells = getLineCells(line);
      numbers[cells[2]] = calculate(numbers[cells[0]], made.operations[line], numbers[cells[1]]);
    }
    fits = true;
    for (int cell = 0; cell < CELLS; ++cell) {
      fits = fits && numbers[cell] >= 1 && numbers[cell] <= rules.maxNumber;
      made.solution[cell] = static_cast<uint8_t>(numbers[cell]);
    }
    fits = fits && isRight(made);
  }

  do {
    made.given = ALL_CELLS;
    while (countCells(made.given) > CELLS - rules.emptyCells) made.given &= ~(1 << random(CELLS));
  } while (!canWorkOut(made.given));

  puzzles[static_cast<int>(forLevel)] = made;
}

int MathGame::getNumber(const int cell) const {
  return isOpen(cell) ? puzzle().entries[cell] : puzzle().solution[cell];
}

bool MathGame::hasEmptyCell() const {
  for (int cell = 0; cell < CELLS; ++cell) {
    if (getNumber(cell) == 0) return true;
  }
  return false;
}

bool MathGame::isSolved() const {
  for (int cell = 0; cell < CELLS; ++cell) {
    if (getNumber(cell) != puzzle().solution[cell]) return false;
  }
  return true;
}

void MathGame::selectFirstEmpty() {
  selected = -1;
  hintCell = -1;
  hintLine = -1;
  replaceOnType = true;
  if (isSolved()) return;
  for (int cell = CELLS - 1; cell >= 0; --cell) {
    if (isOpen(cell) && (selected < 0 || getNumber(cell) == 0 || getNumber(selected) != 0)) {
      selected = static_cast<int8_t>(cell);
    }
  }
}

void MathGame::setLevel(const Level newLevel) {
  level = newLevel;
  selectFirstEmpty();
}

void MathGame::next() {
  if (!isSolved()) return;
  makePuzzle(level);
  selectFirstEmpty();
}

bool MathGame::select(const int cell) {
  if (cell < 0 || cell >= CELLS || !isOpen(cell) || isSolved()) return false;
  if (cell != selected) {
    hintCell = -1;
    hintLine = -1;
  }
  selected = static_cast<int8_t>(cell);
  replaceOnType = true;
  return true;
}

void MathGame::changed() {
  puzzle().wrong &= ~(1 << selected);
  hintCell = -1;
  if (getNumber(selected) == puzzle().solution[selected]) hintLine = -1;
  if (!isSolved()) return;
  score.solved[static_cast<int>(level)]++;
  if (puzzle().revealed == 0) score.solvedAlone++;
  puzzle().wrong = 0;
  selectFirstEmpty();
}

bool MathGame::typeDigit(const int digit) {
  if (selected < 0 || digit < 0 || digit > 9) return false;
  uint8_t& entry = puzzle().entries[selected];
  // No number has three digits, so a third one starts the number again.
  const int start = replaceOnType || entry > 9 ? 0 : entry;
  const int number = start * 10 + digit;
  if (number == 0) return false;  // no number is zero
  entry = static_cast<uint8_t>(number);
  replaceOnType = false;
  changed();
  return true;
}

bool MathGame::deleteDigit() {
  if (selected < 0 || puzzle().entries[selected] == 0) return false;
  puzzle().entries[selected] /= 10;
  replaceOnType = false;
  // One digit less can leave the right number.
  changed();
  return true;
}

int MathGame::check() {
  puzzle().wrong = 0;
  for (int cell = 0; cell < CELLS; ++cell) {
    if (getNumber(cell) != 0 && getNumber(cell) != puzzle().solution[cell]) puzzle().wrong |= 1 << cell;
  }
  return countCells(puzzle().wrong);
}

MathGame::Hint MathGame::giveHint() {
  if (isSolved()) return Hint::None;

  if (hintCell >= 0 && hintCell == selected) {
    puzzle().revealed |= 1 << hintCell;
    changed();
    if (!isSolved()) selectFirstEmpty();
    return Hint::Answer;
  }

  CellMask known = 0;
  CellMask wrong = 0;
  for (int cell = 0; cell < CELLS; ++cell) {
    if (getNumber(cell) == puzzle().solution[cell]) {
      known |= 1 << cell;
    } else if (getNumber(cell) != 0) {
      wrong |= 1 << cell;
    }
  }

  // The selected cell comes first, if a hint can be given for it.
  for (int i = 0; i < CELLS && wrong != 0; ++i) {
    const int cell = (selected + i) % CELLS;
    if (!has(wrong, cell)) continue;
    select(cell);
    puzzle().wrong |= 1 << cell;
    hintCell = static_cast<int8_t>(cell);
    hintLine = -1;
    return Hint::Wrong;
  }
  for (int i = 0; i < CELLS; ++i) {
    const int cell = (selected + i) % CELLS;
    const int line = findLineFor(cell, known);
    if (line < 0) continue;
    select(cell);
    hintCell = static_cast<int8_t>(cell);
    hintLine = static_cast<int8_t>(line);
    return Hint::Line;
  }
  return Hint::None;
}

std::string MathGame::save() const {
  std::ostringstream out;
  out << SAVE_HEADER << ' ' << static_cast<int>(level);
  for (const uint16_t solved : score.solved) out << ' ' << solved;
  out << ' ' << score.solvedAlone << '\n';
  for (const Puzzle& saved : puzzles) {
    for (const Operation operation : saved.operations) out << static_cast<char>(operation);
    for (const uint8_t number : saved.solution) out << ' ' << static_cast<int>(number);
    out << ' ' << saved.given << ' ' << saved.revealed;
    for (const uint8_t entry : saved.entries) out << ' ' << static_cast<int>(entry);
    out << '\n';
  }
  return out.str();
}

bool MathGame::load(const std::string& text) {
  std::istringstream in(text);
  std::string header;
  int newLevel = 0;
  Score newScore;
  in >> header >> newLevel;
  for (uint16_t& solved : newScore.solved) in >> solved;
  in >> newScore.solvedAlone;
  if (!in || header != SAVE_HEADER || newLevel < 0 || newLevel >= LEVELS) return false;

  std::array<Puzzle, LEVELS> loaded;
  for (Puzzle& target : loaded) {
    std::string operations;
    in >> operations;
    if (operations.size() != LINES || operations.find_first_not_of("+-*") != std::string::npos) return false;
    for (int line = 0; line < LINES; ++line) target.operations[line] = static_cast<Operation>(operations[line]);
    const auto readNumbers = [&](std::array<uint8_t, CELLS>& numbers) {
      for (uint8_t& number : numbers) {
        int value = -1;
        in >> value;
        if (!in || value < 0 || value > MAX_NUMBER) return false;
        number = static_cast<uint8_t>(value);
      }
      return true;
    };
    if (!readNumbers(target.solution)) return false;
    in >> target.given >> target.revealed;
    if (!in || target.given > ALL_CELLS || target.revealed > ALL_CELLS || !readNumbers(target.entries)) return false;
    if (!isValid(target)) return false;
  }

  level = static_cast<Level>(newLevel);
  puzzles = loaded;
  score = newScore;
  selectFirstEmpty();
  return true;
}
