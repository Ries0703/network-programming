#include "board.h"
#include <cstring>

Board::Board() { reset(); }

void Board::reset() {
  std::memset(grid, 0, sizeof(grid));
  moveCount = 0;
}

bool Board::place(int x, int y, uint8_t player) {
  if (x < 0 || x >= SIZE || y < 0 || y >= SIZE)
    return false;
  if (grid[x][y] != 0)
    return false;

  grid[x][y] = player;
  moveCount++;
  return true;
}

uint8_t Board::get(int x, int y) const {
  if (x < 0 || x >= SIZE || y < 0 || y >= SIZE)
    return 0;
  return grid[x][y];
}

bool Board::isFull() const { return moveCount >= SIZE * SIZE; }

bool Board::checkWin(int x, int y) {
  if (x < 0 || x >= SIZE || y < 0 || y >= SIZE)
    return false;
  uint8_t player = grid[x][y];
  if (player == 0)
    return false;

  // Directions: Horizontal, Vertical, Diagonal 1 (\), Diagonal 2 (/)
  int directions[4][2] = {
      {1, 0}, // Horizontal
      {0, 1}, // Vertical
      {1, 1}, // Diagonal Down-Right
      {1, -1} // Diagonal Up-Right
  };

  for (auto &dir : directions) {
    int count = 1; // Start with current piece
    count += countDirection(x, y, dir[0], dir[1], player);
    count += countDirection(x, y, -dir[0], -dir[1], player);

    if (count >= 5)
      return true;
  }

  return false;
}

int Board::countDirection(int x, int y, int dx, int dy, uint8_t player) {
  int count = 0;
  for (int i = 1; i < 5; ++i) {
    int nx = x + dx * i;
    int ny = y + dy * i;

    if (nx < 0 || nx >= SIZE || ny < 0 || ny >= SIZE)
      break;
    if (grid[nx][ny] != player)
      break;

    count++;
  }
  return count;
}
