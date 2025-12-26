#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <cstdint>

// OpCodes
enum MessageType : uint16_t {
    LOGIN_REQ = 1,
    LOGIN_RES = 2,
    LIST_USERS_REQ = 3,
    LIST_USERS_RES = 4,   // Followed by Count and N User entries
    CHALLENGE_REQ = 5,
    CHALLENGE_RES = 6,    // Response to requester (Waiting...) or Error
    CHALLENGE_NOTIFY = 7, // Notify target user of challenge
    CHALLENGE_DECISION = 8, // Accept/Decline from target
    GAME_START = 9,
    MOVE_REQ = 10,
    MOVE_NOTIFY = 11,
    GAME_END = 12,        // Includes Result and Log
    STOP_GAME_REQ = 13,   // Forfeit
    UNKNOWN = 99
};

// Fixed Header
#pragma pack(push, 1)
struct PacketHeader {
    uint16_t type;
    uint16_t data_len; // Length of the payload *excluding* header
};

// Payloads

// LOGIN
struct LoginPayload {
    char username[32];
    char password[32];
};

struct LoginResponse {
    uint8_t status; // 1=OK, 0=Fail
    char message[64]; // "Authentication successful" or error
    int current_elo;
};

// LIST USERS
// Req: Empty
// Res: Handled dynamically (Count + Array of UserInfo)
struct UserInfo {
    char username[32];
    int elo;
    uint8_t status; // 0=IDLE, 1=PLAYING
};

// CHALLENGE
struct ChallengeRequest {
    char target_username[32];
};

// Notify the target that someone challenged them
struct ChallengeNotify {
    char challenger_username[32];
    int challenger_elo;
};

// Target determines if they Accept(1) or Decline(0)
struct ChallengeDecision {
    char challenger_username[32];
    uint8_t accepted; // 1=Yes, 0=No
};

// GAME
struct GameStartPayload {
    char opponent_username[32];
    int opponent_elo;
    uint8_t your_symbol; // 1='X' (Go Protocol), 2='O'
};

struct MovePayload {
    int x;
    int y;
};

// Server notifies result
struct GameEndPayload {
    uint8_t result; // 0=Draw, 1=YouWin, 2=YouLose
    int new_elo;
    // Log data follows this struct dynamically
};

#pragma pack(pop)

#endif // PROTOCOL_H
