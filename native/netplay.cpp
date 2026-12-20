#include "netplay.h"
#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
namespace netplay {
namespace {
struct Packet {
  uint32_t magic = 0x4E504C59;
  uint32_t frame = 0;
  uint16_t buttons = 0;
  uint16_t flags = 0;
  uint8_t analog[8] = {};
  int16_t lx=0, ly=0, rx=0, ry=0;
};
int g_mode = 0, g_sock = -1;
sockaddr_in g_peer{};
bool g_have_peer = false;
std::mutex g_mu;
input::Pad g_remote{};
std::atomic<bool> g_started{false};
std::atomic<uint32_t> g_frame{0};
std::atomic<uint32_t> g_remote_frame{0};
std::atomic<long long> g_skip_until{0};
std::atomic<long long> g_last_send{0};
std::atomic<uint32_t> g_last_sent_frame{0xFFFFFFFF};
void RecvLoop() {
  Packet pkt;
  while (true) {
    sockaddr_in from{}; socklen_t len = sizeof(from);
    ssize_t n = recvfrom(g_sock,&pkt,sizeof(pkt),0,(sockaddr*)&from,&len);
    if (n != (ssize_t)sizeof(pkt) || pkt.magic != 0x4E504C59) continue;
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_have_peer && g_mode == 2 && pkt.frame >= kDelay) g_frame.store(pkt.frame - kDelay);
      g_peer = from; g_have_peer = true;
    if (pkt.frame > g_remote_frame.load()) g_remote_frame.store(pkt.frame);
    g_remote.connected = true;
    g_remote.buttons = pkt.buttons;
    memcpy(g_remote.analog, pkt.analog, 8);
    g_remote.lx=pkt.lx; g_remote.ly=pkt.ly;
    g_remote.rx=pkt.rx; g_remote.ry=pkt.ry;
  }
}
void Start() {
  FILE* f = fopen("/storage/emulated/0/ShaolinMonks/netplay.txt", "r");
  if (!f) return;
  char line[256], ip[64] = "";
  int port = 45454;
  std::string mode;
  while (fgets(line, sizeof(line), f)) {
    char key[32], val[128];
    if (sscanf(line, "%31[^=]=%127s", key, val) == 2) {
      if (!strcmp(key,"mode")) mode = val;
      if (!strcmp(key,"ip")) strncpy(ip, val, 63);
      if (!strcmp(key,"port")) port = atoi(val);
    }
  }
  fclose(f);
  if (mode == "host") g_mode = 1;
  else if (mode == "guest") g_mode = 2;
  else return;
  g_sock = socket(AF_INET, SOCK_DGRAM, 0);
  if (g_sock < 0) { g_mode = 0; return; }
  if (g_mode == 1) {
    sockaddr_in a{}; a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = INADDR_ANY;
    bind(g_sock, (sockaddr*)&a, sizeof(a));
  } else {
    g_peer.sin_family = AF_INET;
    g_peer.sin_port = htons(port);
    inet_pton(AF_INET, ip, &g_peer.sin_addr);
    
  }
  std::thread(RecvLoop).detach();
}
} // namespace
int LocalPort() {
  if (!g_started.exchange(true)) Start();
  return (g_mode == 2) ? 1 : 0;
}
bool Active() {
  if (!g_started.exchange(true)) Start();
  return g_mode != 0;
}
void Frame() {
  if (!g_started.exchange(true)) Start();
  if (g_mode != 0) g_frame.fetch_add(1);
}
input::Pad Apply(int port, input::Pad local) {
  if (!g_started.exchange(true)) Start();
  if (g_mode == 0) return local;
  uint32_t frame = g_frame.load();
  int local_port = (g_mode == 2) ? 1 : 0;
  auto send_all = [&]{
    for (int i = 7; i >= 0; i--) {
      uint32_t f = frame + kDelay - i;
      Packet pkt; Slot sl;
      { std::lock_guard<std::mutex> lock(g_mu); sl = g_local_buf[f & 511]; }
      if (sl.frame != f) continue;
      pkt.frame = f; pkt.buttons = sl.pad.buttons; pkt.flags = sl.flags;
      memcpy(pkt.analog, sl.pad.analog, 8);
      pkt.lx=sl.pad.lx; pkt.ly=sl.pad.ly; pkt.rx=sl.pad.rx; pkt.ry=sl.pad.ry;
      std::lock_guard<std::mutex> lock(g_mu);
      if (g_mode == 2 || g_have_peer)
        sendto(g_sock,&pkt,sizeof(pkt),0,(sockaddr*)&g_peer,sizeof(g_peer));
    }
  };
  if (port == 0) {
    g_physical = local;
    if (g_mode == 1 && (local.buttons & 0xC000) == 0xC000) g_unlocked = true;
    uint32_t f = frame + kDelay;
    std::lock_guard<std::mutex> lock(g_mu);
    Slot &sl = g_local_buf[f & 511];
    if (sl.frame != f) { sl.frame = f; sl.pad = g_physical; sl.flags = g_unlocked ? 1 : 0; }
  }
  if (port == 0) send_all();
  int tick = 0;
  while (!g_have_peer) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    if (port == 0 && ++tick % 20 == 0) send_all();
  }
  input::Pad empty{}; empty.connected = true;
  if (frame < kDelay) return empty;
  Slot remote_sl, local_sl;
  tick = 0;
  while (true) {
    { std::lock_guard<std::mutex> lock(g_mu);
      remote_sl = g_remote_buf[frame & 511];
      local_sl = g_local_buf[frame & 511]; }
    if (remote_sl.frame == frame && local_sl.frame == frame) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    if (port == 0 && ++tick % 50 == 0) send_all();
  }
  Slot host_sl = (g_mode == 1) ? local_sl : remote_sl;
  if (port == 1 && !(host_sl.flags & 1)) return empty;
  return (port == local_port) ? local_sl.pad : remote_sl.pad;
}
} // namespace netplay
