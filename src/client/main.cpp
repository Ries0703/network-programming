#include <arpa/inet.h>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>
#include <vector>

#include "../common/board.h"
#include "../common/network_utils.h"
#include "../common/protocol.h"

// ANSI Colors
#define CLR_CLS "\033[H\033[J"
#define CLR_RED "\033[1;31m"
#define CLR_GRN "\033[1;32m"
#define CLR_YEL "\033[1;33m"
#define CLR_BLU "\033[1;34m"
#define CLR_CYN "\033[1;36m"
#define CLR_WHT "\033[1;37m"
#define CLR_RST "\033[0m"

enum State { LOGIN, LOBBY, WAITING_CHALLENGE, IN_GAME };

int sock = 0;
State currentState = LOGIN;
std::string myUsername;
std::string challengerName;
Board gameBoard;
uint8_t mySymbol = 0;
bool isMyTurn = false;
char statusMsg[128] = "";

// Navigation
int cursorX = 10;
int cursorY = 10;
struct termios orig_termios;
bool rawModeEnabled = false;

void disableRawMode() {
  if (rawModeEnabled) {
    // Restore Main Screen & Show Cursor
    std::cout << "\033[?1049l\033[?25h" << std::flush;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
    rawModeEnabled = false;
  }
}

void enableRawMode() {
  if (!rawModeEnabled) {
    tcgetattr(STDIN_FILENO, &orig_termios);
    atexit(disableRawMode);
    struct termios raw = orig_termios;
    raw.c_lflag &= ~(ECHO | ICANON); // Disable echo and canonical mode
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
    rawModeEnabled = true;

    // Switch to Alternate Screen Buffer & Hide Cursor
    std::cout << "\033[?1049h\033[?25l" << std::flush;
  }
}

// Standard ANSI Colors
#define BG_BLK "\033[40m"
#define BG_RED "\033[41m"
#define BG_GRN "\033[42m"
#define BG_YEL "\033[43m"
#define BG_BLU "\033[44m"
#define BG_MAG "\033[45m"
#define BG_CYN "\033[46m"
#define BG_WHT "\033[47m"
#define BG_GRY "\033[100m" // Bright Black (Gray)
#define TXT_BLK "\033[30m"

void drawBoard() {
  std::stringstream ss;
  // Move cursor to home (0,0)
  ss << "\033[H";
  // Compact Header: 1 Line
  ss << CLR_YEL << "--- CARO [ " << (isMyTurn ? "YOUR TURN" : "WAITING")
     << " ] "
     << "You: " << (mySymbol == 1 ? "X" : "O") << " ---\033[K\n"
     << CLR_RST;

  for (int r = 0; r < 20; ++r) {
    ss << "    "; // Left spacer
    for (int c = 0; c < 20; ++c) {
      uint8_t cell = gameBoard.get(r, c);
      bool isCursor = (r == cursorX && c == cursorY);
      bool isEven = (r + c) % 2 == 0;

      // Select Background
      std::string bg;
      if (isCursor)
        bg = BG_YEL; // Highlight
      else if (isEven)
        bg = BG_WHT;
      else
        bg = BG_GRY;

      // Select Content (2 chars width)
      std::string content = "  ";
      if (cell == 1) {
        content = "XX";
        if (!isCursor)
          bg = BG_RED;
      } else if (cell == 2) {
        content = "OO";
        if (!isCursor)
          bg = BG_BLU;
      }

      ss << bg << (((cell == 1 || cell == 2) && !isCursor) ? TXT_BLK : "")
         << content << CLR_RST;
    }
    // Clear rest of the line
    ss << "\033[K\n";
  }

  // Controls immediately after board (Line 22)
  ss << "Controls: [WASD] Move, [Space] Place, [Q] Quit.\033[K\n";
  ss << "> \033[K";

  // Clear everything else below (Lines 24+)
  ss << "\033[J";

  // Output everything in one go
  std::cout << ss.str() << std::flush;
}

void showLobby() {
  std::cout << CLR_CLS;
  std::cout << CLR_BLU << "--- LOBBY ---\n" << CLR_RST;
  std::cout << "Logged in as: " << myUsername << "\n";
  std::cout << "Status: " << statusMsg << "\n\n";
  std::cout << "Commands:\n";
  std::cout << "  list              - Refresh online users\n";
  std::cout << "  challenge [user]  - Challenge a player\n";
  std::cout << "  quit              - Exit\n\n";
  std::cout << "> " << std::flush;
}

void showLogin() {
  std::cout << CLR_CLS;
  std::cout << "--- LOGIN ---\n";
  std::cout << "Format: username password\n";
  std::cout << "Msg: " << statusMsg << "\n";
  std::cout << "> " << std::flush;
}

void handleInput() {
  if (currentState == IN_GAME) {
    char c;
    if (read(STDIN_FILENO, &c, 1) == 1) {
      int dx = 0, dy = 0;
      if (c == 'w')
        dx = -1;
      else if (c == 's')
        dx = 1;
      else if (c == 'a')
        dy = -1;
      else if (c == 'd')
        dy = 1;
      else if (c == 'q') {
        sendPacket(sock, STOP_GAME_REQ, NULL, 0);
        return;
      } else if (c == ' ' || c == '\n') {
        // Place Move
        if (isMyTurn) {
          if (gameBoard.place(cursorX, cursorY, mySymbol)) {
            MovePayload mv = {cursorX, cursorY};
            sendPacket(sock, MOVE_REQ, &mv, sizeof(mv));
            isMyTurn = false;
            drawBoard();
          } else {
            // Invalid move, redraw to clear potential error message
            drawBoard();
          }
        } else {
          // Not your turn, redraw to clear potential error message
          drawBoard();
        }
        return;
      } else if (c == '\033') { // Escape sequence
        char seq[2];
        if (read(STDIN_FILENO, &seq[0], 1) == 1 &&
            read(STDIN_FILENO, &seq[1], 1) == 1) {
          if (seq[0] == '[') {
            if (seq[1] == 'A')
              dx = -1; // Up
            else if (seq[1] == 'B')
              dx = 1; // Down
            else if (seq[1] == 'C')
              dy = 1; // Right
            else if (seq[1] == 'D')
              dy = -1; // Left
          }
        }
      }

      if (dx != 0 || dy != 0) {
        int nx = cursorX + dx;
        int ny = cursorY + dy;
        if (nx >= 0 && nx < 20 && ny >= 0 && ny < 20) {
          cursorX = nx;
          cursorY = ny;
          drawBoard();
        }
      }
    }
    return;
  }

  // Canonical Mode Handling (Login/Lobby)
  std::string line;
  std::getline(std::cin, line);
  if (line.empty())
    return;

  if (currentState == LOGIN) {
    char u[32], p[32];
    if (sscanf(line.c_str(), "%31s %31s", u, p) == 2) {
      LoginPayload pl;
      strcpy(pl.username, u);
      strcpy(pl.password, p);
      sendPacket(sock, LOGIN_REQ, &pl, sizeof(pl));
      myUsername = u;
      strcpy(statusMsg, "Logging in...");
    } else {
      strcpy(statusMsg, "Invalid Format");
      showLogin();
    }
  } else if (currentState == LOBBY) {
    char cmd[32], arg[32];
    int n = sscanf(line.c_str(), "%31s %31s", cmd, arg);

    if (strcmp(cmd, "list") == 0) {
      sendPacket(sock, LIST_USERS_REQ, NULL, 0);
    } else if (strcmp(cmd, "challenge") == 0 && n == 2) {
      ChallengeRequest req;
      strcpy(req.target_username, arg);
      sendPacket(sock, CHALLENGE_REQ, &req, sizeof(req));
      strcpy(statusMsg, "Challenge Sent...");
      currentState = WAITING_CHALLENGE;
      showLobby();
    } else if (strcmp(cmd, "quit") == 0) {
      exit(0);
    } else if (strcmp(cmd, "y") == 0 || strcmp(cmd, "n") == 0) {
      if (!challengerName.empty()) {
        ChallengeDecision dec;
        strncpy(dec.challenger_username, challengerName.c_str(), 31);
        dec.accepted = (strcmp(cmd, "y") == 0);
        sendPacket(sock, CHALLENGE_DECISION, &dec, sizeof(dec));
        std::cout << (dec.accepted ? "Accepting...\n" : "Declining...\n");
        challengerName.clear();
      } else {
        std::cout << "No pending challenge.\n> " << std::flush;
      }
    }
  } else if (currentState == WAITING_CHALLENGE) {
    // ...
  }
}

void handleNetwork() {
  PacketHeader header;
  if (!recvAll(sock, &header, sizeof(PacketHeader))) {
    disableRawMode(); // Ensure restoration
    std::cout << "\nServer Disconnected.\n";
    exit(0);
  }

  std::vector<char> buffer(header.data_len);
  if (header.data_len > 0)
    recvAll(sock, buffer.data(), header.data_len);

  switch (header.type) {
  case LOGIN_RES: {
    LoginResponse *p = (LoginResponse *)buffer.data();
    if (p->status == 1) {
      currentState = LOBBY;
      strcpy(statusMsg, "Welcome!");
      showLobby();
    } else {
      snprintf(statusMsg, 128, "Error: %s", p->message);
      showLogin();
    }
    break;
  }
  case LIST_USERS_RES: {
    size_t count = header.data_len / sizeof(UserInfo);
    UserInfo *users = (UserInfo *)buffer.data();
    std::cout << "\n--- Online Users ---\n";
    for (size_t i = 0; i < count; ++i) {
      std::cout << users[i].username << " [ELO: " << users[i].elo << "] "
                << (users[i].status ? "(Playing)" : "") << "\n";
    }
    std::cout << "\n> " << std::flush;
    break;
  }
  case CHALLENGE_RES: {
    struct ChalRes {
      uint8_t c;
      char m[32];
    } *p = (ChalRes *)buffer.data();
    strcpy(statusMsg, p->m);
    if (p->c == 0)
      currentState = LOBBY; // Failed
    showLobby();
    break;
  }
  case CHALLENGE_NOTIFY: {
    ChallengeNotify *p = (ChallengeNotify *)buffer.data();
    std::cout << "\n!! CHALLENGE from " << p->challenger_username
              << " (ELO: " << p->challenger_elo << ")\n";
    challengerName = p->challenger_username;
    snprintf(statusMsg, 128, "Challenge from %s", p->challenger_username);
    std::cout << "Type 'y' to accept, 'n' to decline.\n> " << std::flush;
    break;
  }
  case GAME_START: {
    GameStartPayload *p = (GameStartPayload *)buffer.data();
    mySymbol = p->your_symbol;
    gameBoard.reset();
    isMyTurn = (mySymbol == 1); // X goes first
    currentState = IN_GAME;
    enableRawMode(); // Enable Raw Mode
    drawBoard();
    break;
  }
  case MOVE_NOTIFY: {
    MovePayload *p = (MovePayload *)buffer.data();
    gameBoard.place(p->x, p->y, (mySymbol == 1 ? 2 : 1));
    isMyTurn = true;
    drawBoard();
    break;
  }
  case GAME_END: {
    disableRawMode(); // Disable Raw Mode
    // Payload: GameEndPayload + Log String
    // We need to parse manually
    GameEndPayload *p = (GameEndPayload *)buffer.data();
    size_t logLen = header.data_len - sizeof(GameEndPayload);
    std::string logMsg(buffer.data() + sizeof(GameEndPayload), logLen);

    std::cout << CLR_CLS;
    if (p->result == 0)
      std::cout << "DRAW!\n";
    else if ((p->result == 1 && mySymbol == 1) ||
             (p->result == 2 && mySymbol == 2))
      std::cout << CLR_GRN << "YOU WON!\n" << CLR_RST;
    else
      std::cout << CLR_RED << "YOU LOSE!\n" << CLR_RST;

    std::cout << "New ELO: " << p->new_elo << "\n";
    std::cout << "\n--- MATCH LOG ---\n" << logMsg << "\n";
    std::cout << "Press Enter to return to lobby...";

    std::string dummy;
    std::getline(std::cin, dummy); // Blocking wait for ack

    strcpy(statusMsg, "Ready");
    currentState = LOBBY;
    showLobby();
    break;
  }
  }
}

int main(int argc, char const *argv[]) {
  if (argc < 3) {
    std::cout << "Usage: ./client <ip> <port>\n";
    return -1;
  }

  if ((sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
    perror("Socket creation error");
    return -1;
  }

  struct sockaddr_in serv_addr;
  serv_addr.sin_family = AF_INET;
  serv_addr.sin_port = htons(std::stoi(argv[2]));

  if (inet_pton(AF_INET, argv[1], &serv_addr.sin_addr) <= 0) {
    perror("Invalid address/ Address not supported");
    return -1;
  }

  if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
    perror("Connection Failed");
    return -1;
  }

  showLogin();

  fd_set read_fds;
  while (true) {
    FD_ZERO(&read_fds);
    FD_SET(0, &read_fds); // STDIN
    FD_SET(sock, &read_fds);

    if (select(sock + 1, &read_fds, NULL, NULL, NULL) < 0) {
      if (errno == EINTR)
        continue;
      perror("select");
      break;
    }

    if (FD_ISSET(0, &read_fds)) {
      handleInput();
    }

    if (FD_ISSET(sock, &read_fds)) {
      handleNetwork();
    }
  }

  disableRawMode();
  return 0;
}
