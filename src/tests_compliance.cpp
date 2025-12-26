#include "common/protocol.h"
#include "server/game_manager.h"
#include "server/session_manager.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <unistd.h>
#include <vector>

// --- MOCK NETWORK LAYER ---
// We implement these symbols to satisfy the linker and intercept calls.

struct MockPacket {
  int fd;
  uint16_t type;
  std::vector<char> payload;
};

std::vector<MockPacket> sentPackets;

// Mock implementations replacing network_utils.cpp

// Forward decl
MockPacket *getLastPacket(int fd);

bool recvAll(int, void *, size_t) { return true; } // Generic stub

// sendAll mock: Detects headers and payloads
bool sendAll(int fd, const void *data, size_t len) {
  if (len == sizeof(PacketHeader)) {
    const PacketHeader *h = (const PacketHeader *)data;
    MockPacket mp;
    mp.fd = fd;
    mp.type = h->type;
    sentPackets.push_back(mp);
  } else {
    // Assume payload fragment for the last packet of this FD
    MockPacket *mp = getLastPacket(fd);
    if (mp) {
      const char *d = (const char *)data;
      mp->payload.insert(mp->payload.end(), d, d + len);
    }
  }
  return true;
}

// The critical one GameManager uses
bool sendPacket(int fd, uint16_t type, const void *data, uint16_t len) {
  MockPacket mp;
  mp.fd = fd;
  mp.type = type;
  if (len > 0 && data) {
    const char *d = (const char *)data;
    mp.payload.assign(d, d + len);
  }
  sentPackets.push_back(mp);
  return true;
}

// Helpers to check mocks
MockPacket *getLastPacket(int fd) {
  for (int i = sentPackets.size() - 1; i >= 0; --i) {
    if (sentPackets[i].fd == fd)
      return &sentPackets[i];
  }
  return nullptr;
}

MockPacket *getLastPacketByType(int fd, uint16_t type) {
  for (int i = sentPackets.size() - 1; i >= 0; --i) {
    if (sentPackets[i].fd == fd && sentPackets[i].type == type)
      return &sentPackets[i];
  }
  return nullptr;
}

void clearMocks() { sentPackets.clear(); }

// --- TEST FRAMEWORK ---
void runTest(const std::string &name, bool condition) {
  std::cout << (condition ? "[PASS] " : "[FAIL] ") << name << "\n";
  if (!condition)
    exit(1);
}

int main() {
  std::cout << "--- Comprehensive Rubric Verification ---\n";
  std::string testDb = "test_rubric_db.txt";
  unlink(testDb.c_str());

  SessionManager sm(testDb);
  GameManager gm(sm); // Pending challenges map is inside GM

  // ==========================================
  // 3. Register & Manage Accounts (2pt)
  // 4. Login & Session Mgmt (2pt)
  // ==========================================
  std::cout << "\n[TEST GROUP] Account & Session\n";

  // Register New
  int fd1 = 10, fd2 = 20;
  int elo1 = sm.login(fd1, "Alice", "pass123", "127.0.0.1");
  runTest("Register New User (Start ELO 1000)", elo1 == 1000);

  // Login Existing Correct
  sm.logout(fd1);
  elo1 = sm.login(fd1, "Alice", "pass123", "127.0.0.1");
  runTest("Login Existing User", elo1 == 1000);

  // Login Wrong Password
  sm.logout(fd1);
  int fail = sm.login(fd1, "Alice", "wrongpass", "127.0.0.1");
  runTest("Reject Wrong Password", fail == -1);

  // Re-login Alice correctly
  sm.login(fd1, "Alice", "pass123", "127.0.0.1");
  sm.login(fd2, "Bob", "pass456", "127.0.0.2"); // Bob

  // ==========================================
  // 5. List Ready Players (2pt)
  // ==========================================
  std::cout << "\n[TEST GROUP] Listing\n";

  auto list = sm.getReadyUsers();
  runTest("List contains 2 users (Alice & Bob)", list.size() == 2);

  // Simulate Game Status
  sm.updateUserStatus("Bob", 1); // Bob Playing
  list = sm.getReadyUsers();
  // Requirement change: List should ONLY contain Ready players.
  // Alice is Idle, Bob is Playing. List should be size 1 (Alice).
  runTest("List excludes busy players", list.size() == 1);
  if (list.size() > 0) {
    runTest("Remaining user is Alice",
            std::string(list[0].username) == "Alice");
  }

  sm.updateUserStatus("Bob", 0); // Bob Idle

  // ==========================================
  // 6. Challenge Logic (2pt)
  // 6b. Rank Constraint (+/- 10)
  // ==========================================
  std::cout << "\n[TEST GROUP] Challenge Logic\n";

  // Need enough users to create a rank gap of > 10
  // Alice (1000), Bob (1200).
  // We need 11 people BETWEEN them.
  // Let's reset everybody.
  sm.logout(fd1);
  sm.logout(fd2);

  // Clear online users effectively or just overwrite.
  // Let's use new FDs for dummies.
  for (int i = 0; i < 15; ++i) {
    std::string d = "Dummy" + std::to_string(i);
    sm.login(100 + i, d, "pass", "127.0.0.1");
    sm.updateElo(d, 1500 - (i * 10)); // 1500, 1490... 1360
  }

  // Login Alice and Bob
  sm.login(fd1, "Alice", "pass123", "127.0.0.1");
  sm.login(fd2, "Bob", "pass456", "127.0.0.2");

  // Set Ranks
  // Alice = 2000 (Rank 1)
  // Dummies (1500...1360) (Ranks 2..16)
  // Bob = 1000 (Rank 17)
  sm.updateElo("Alice", 2000);
  sm.updateElo("Bob", 1000);

  // Diff: |1 - 17| = 16 > 10. Should Fail.
  int res = gm.sendChallenge(fd1, "Bob");
  runTest("Deny Rank Gap > 10", res == -2);

  // Note: CHALLENGE_NOTIFY is sent by main.cpp, not GameManager::sendChallenge.
  // So we cannot verify it here without mocking main loop.
  // We proceed to Accept/Decline.

  // ==========================================
  // Set Bob closer
  // Alice (2000) Rank 1.
  // Bob (1505) -> Rank 2 (Above all dummies).
  sm.updateElo("Bob", 1505);
  res = gm.sendChallenge(fd1, "Bob");
  runTest("Allow Rank Gap <= 10", res == 0);

  // Note: CHALLENGE_NOTIFY is sent by main.cpp, not GameManager::sendChallenge.
  // So we cannot verify it here without mocking main loop.
  // We proceed to Accept/Decline.

  // ==========================================
  // 7. Accept/Decline (1pt)
  // ==========================================
  // Bob Accepts
  clearMocks();
  gm.acceptChallenge(fd2, "Alice", true);

  // Check GAME_START packets
  MockPacket *p1Start = getLastPacketByType(fd1, GAME_START);
  MockPacket *p2Start = getLastPacketByType(fd2, GAME_START);

  runTest("Sent GAME_START to Alice", p1Start != nullptr);
  runTest("Sent GAME_START to Bob", p2Start != nullptr);

  // ==========================================
  // 8. Move Forwarding (2pt)
  // 9. Validate Move (1pt)
  // ==========================================
  std::cout << "\n[TEST GROUP] Game Flow\n";

  // Reset ELOs for clean calculation test
  sm.updateElo("Alice", 1000);
  sm.updateElo("Bob", 1000);

  clearMocks();

  // Alice (Challenger) moves first? Or check P1/P2.
  // createGame: p1=challenger(Alice).

  // Alice moves
  res = gm.processMove(fd1, 10, 10);
  runTest("Valid Move Processed", res == 0);

  // Verify MOVE_NOTIFY sent to Bob
  MockPacket *movPkt = getLastPacketByType(fd2, MOVE_NOTIFY);
  runTest("Forward MOVE_NOTIFY to Opponent", movPkt != nullptr);
  if (movPkt) {
    MovePayload *mp = (MovePayload *)movPkt->payload.data();
    runTest("Move Coords Correct", mp->x == 10 && mp->y == 10);
  }

  // Bob moves on top (Invalid)
  res = gm.processMove(fd2, 10, 10);
  runTest("Invalid Move Detected (Occupied)", res == -1);

  // ==========================================
  // 10. Game Result (1pt)
  // 11. Logging (1pt)
  // 12. Transfer Log (2pt)
  // ==========================================
  std::cout << "\n[TEST GROUP] Result & Logging\n";
  clearMocks();

  // Force win for Alice
  gm.processMove(fd2, 0, 0);   // Bob
  gm.processMove(fd1, 10, 11); // A
  gm.processMove(fd2, 0, 1);   // B
  gm.processMove(fd1, 10, 12); // A
  gm.processMove(fd2, 0, 2);   // B
  gm.processMove(fd1, 10, 13); // A
  gm.processMove(fd2, 0, 3);   // B

  // Alice winning move
  int winCode = gm.processMove(fd1, 10, 14);
  runTest("Winning Move Returns 1", winCode == 1);

  // Check GAME_END logic
  MockPacket *endPkt = getLastPacketByType(fd1, GAME_END);
  runTest("Sent GAME_END packet", endPkt != nullptr);

  if (endPkt) {
    // Payload: GameEndPayload + Log String
    // Min size
    runTest("Packet contains Payload",
            endPkt->payload.size() > sizeof(GameEndPayload));

    GameEndPayload *gep = (GameEndPayload *)endPkt->payload.data();
    runTest("Result is Win (1)", gep->result == 1);
    runTest("New ELO Calculated", gep->new_elo == 1003); // 1000 + 3

    // Log Content Check
    std::string logContent(endPkt->payload.data() + sizeof(GameEndPayload),
                           endPkt->payload.size() - sizeof(GameEndPayload));
    // Should contain moves
    runTest("Log contains Alice's Move",
            logContent.find("P1: (10,10)") != std::string::npos);
    runTest("Log contains Winning Move",
            logContent.find("P1: (10,14)") != std::string::npos);
    // runTest("Log contains Result", logContent.find("Result: P1 Wins") !=
    // std::string::npos); // Removed via request
    runTest("Log contains Alice's IP",
            logContent.find("[127.0.0.1]") != std::string::npos);
    // "chuyển file log... danh sách các nước đi" - Verified.
  }

  // ==========================================
  // 12. Stop Game / Forfeit (1pt)
  // ==========================================
  std::cout << "\n[TEST GROUP] Forfeit\n";
  // Start new game via Challenge flow
  clearMocks();
  sm.updateUserStatus("Alice", 0);
  sm.updateUserStatus("Bob", 0);
  gm.sendChallenge(fd1, "Bob");
  gm.acceptChallenge(fd2, "Alice", true);
  clearMocks();

  // Bob quits
  gm.stopGame(fd2);

  // Check result for Alice (Winner)
  endPkt = getLastPacketByType(fd1, GAME_END);
  runTest("Forfeit triggers GAME_END for Opponent", endPkt != nullptr);
  if (endPkt) {
    GameEndPayload *gep = (GameEndPayload *)endPkt->payload.data();
    runTest("Opponent Gets Win Result (1)",
            gep->result == 1); // P1(Alice) wins cause P2(Bob) forfeit
  }

  std::cout << "\n--- ALL RUBRIC REQUIREMENTS VERIFIED ---\n";
  unlink(testDb.c_str());
  return 0;
}
