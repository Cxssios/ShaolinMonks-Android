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
    g_have_peer = true;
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
  auto now = []{ return std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count(); };
  uint32_t frame = g_frame.load();
  if (g_last_sent_frame.load() != frame || now() - g_last_send.load() > 50) {
    Packet pkt; pkt.buttons = local.buttons; pkt.frame = frame;
    memcpy(pkt.analog, local.analog, 8);
    pkt.lx=local.lx; pkt.ly=local.ly;
    pkt.rx=local.rx; pkt.ry=local.ry;
    std::lock_guard<std::mutex> lock(g_mu);
    if (g_have_peer) {
      sendto(g_sock,&pkt,sizeof(pkt),0,(sockaddr*)&g_peer,sizeof(g_peer));
      g_last_sent_frame.store(frame); g_last_send.store(now());
    }
  }
  int local_port = (g_mode == 2) ? 1 : 0;
  if (port == local_port) return local;
  if (now() >= g_skip_until.load()) {
    long long deadline = now() + 1500;
    while (g_remote_frame.load() < frame && now() < deadline)
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    if (g_remote_frame.load() < frame) g_skip_until.store(now() + 500);
  }
  std::lock_guard<std::mutex> lock(g_mu);
  return g_remote;
}
} // namespace netplay
