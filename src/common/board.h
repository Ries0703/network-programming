#ifndef BOARD_H
#define BOARD_H

#include <cstdint>
#include <vector>

class Board {
public:
  static const int SIZE = 20;

  Board();

  // Returns true if move is valid and placed
  bool place(int x, int y, uint8_t player);

  // Returns true if the move at (x, y) caused a win
  bool checkWin(int x, int y);

  // Returns true if board is full (Draw)
  bool isFull() const;

  // Get cell value (0=Empty, 1=X, 2=O)
  uint8_t get(int x, int y) const;

  void reset();

private:
  uint8_t grid[SIZE][SIZE];
  int moveCount;

  // Helper to count consecutive stones in a direction
  int countDirection(int x, int y, int dx, int dy, uint8_t player);
};

#endif // BOARD_H
