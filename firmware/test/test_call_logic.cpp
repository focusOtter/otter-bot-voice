// Host tests for the board-independent call logic:
//   g++ -std=c++17 -Wall -Wextra -I firmware/otter_realtime firmware/test/test_call_logic.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <cstring>
#include "call_logic.h"

using namespace otter;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

int main() {
  {  // one press per click, bounces ignored, release never counts
    ButtonDebouncer b(30);
    CHECK(!b.pressed(true, 0));
    CHECK(!b.pressed(false, 5));
    CHECK(!b.pressed(true, 10));
    CHECK(!b.pressed(true, 39));
    CHECK(b.pressed(true, 40));
    CHECK(!b.pressed(true, 500));
    CHECK(!b.pressed(false, 600));
    CHECK(!b.pressed(false, 700));
    CHECK(!b.pressed(true, 800));
    CHECK(b.pressed(true, 830));
  }
  {  // same button starts and ends the call
    CHECK(onButtonPress(CallState::Idle) == CallAction::Start);
    CHECK(onButtonPress(CallState::Connecting) == CallAction::Hangup);
    CHECK(onButtonPress(CallState::Live) == CallAction::Hangup);
    CHECK(onButtonPress(CallState::Connecting, true) == CallAction::Cancel);
    CHECK(onButtonPress(CallState::Idle, true) == CallAction::Cancel);
  }
  {  // mic stays shut while the speaker plays and for the tail after
    CHECK(!micOpen(512, 10000, 0));
    CHECK(!micOpen(0, 10000, 9900));
    CHECK(micOpen(0, 10000, 9700));
    CHECK(micOpen(0, 5, 4294967000u));  // millis() wrap
  }
  {  // status light follows the call
    CHECK(callLight(CallState::Idle, true, false) == CallLight::Off);
    CHECK(callLight(CallState::Connecting, true, false) == CallLight::Wait);
    CHECK(callLight(CallState::Live, true, false) == CallLight::Listening);
    CHECK(callLight(CallState::Live, true, true) == CallLight::Wait);
    CHECK(callLight(CallState::Live, false, false) == CallLight::OtterTalking);
    CHECK(callLight(CallState::Live, false, true) == CallLight::OtterTalking);
  }
  {
    CHECK(!callExpired(599999, 0, 10));
    CHECK(callExpired(600000, 0, 10));
    CHECK(!callExpired(99999999, 0, 0));
  }
  {
    CHECK(micToPcm16(0x7fffffff, 13) == 32767);
    CHECK(micToPcm16((int32_t)0x80000000, 13) == -32768);
    CHECK(micToPcm16(1000 << 13, 13) == 1000);
    CHECK(applyVolume(-20000, 50) == -10000);
  }
  {
    HttpsUrl u;
    CHECK(parseHttpsUrl("https://tokens.example.com/v1/realtime/token", u));
    CHECK(!strcmp(u.host, "tokens.example.com") && u.port == 443 && !strcmp(u.path, "/v1/realtime/token"));
    CHECK(parseHttpsUrl("https://10.0.0.5:8443/v1/realtime/token", u));
    CHECK(!strcmp(u.host, "10.0.0.5") && u.port == 8443);
    CHECK(parseHttpsUrl("https://host", u) && !strcmp(u.path, "/"));
    CHECK(!parseHttpsUrl("http://host/v1/realtime/token", u));
    CHECK(!parseHttpsUrl("https://:443/x", u));
    CHECK(!parseHttpsUrl("https://host:99999/x", u));
  }
  std::printf(failures ? "%d failure(s)\n" : "all call logic tests passed\n", failures);
  return failures ? 1 : 0;
}
