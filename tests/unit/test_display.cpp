// SPDX-License-Identifier: MIT
// Tests for wl::DisplayHandle.
// These tests exercise null/error-path logic without a live Wayland compositor.
#include <wl/display.hpp>

#include <gtest/gtest.h>
#include <sys/socket.h>
#include <unistd.h>

// ── DisplayHandle tests
// ───────────────────────────────────────────────────────

TEST(DisplayHandle, DefaultIsNull) {
  wl::DisplayHandle dh;
  EXPECT_TRUE(dh.IsNull());
}

TEST(DisplayHandle, GetReturnsNullWhenDisconnected) {
  wl::DisplayHandle dh;
  EXPECT_EQ(dh.Get(), nullptr);
}

TEST(DisplayHandle, BoolConversionFalseWhenDisconnected) {
  wl::DisplayHandle dh;
  EXPECT_FALSE(static_cast<bool>(dh));
}

TEST(DisplayHandle, ConnectToNonexistentDisplayReturnsFalse) {
  // Use a name that is guaranteed not to exist so Connect() returns false.
  wl::DisplayHandle dh;
  EXPECT_FALSE(dh.Connect("nonexistent-wayland-display-xyz-99999"));
  EXPECT_TRUE(dh.IsNull());
}

TEST(DisplayHandle, DisconnectOnNullIsSafe) {
  // Disconnect() on a null handle must be a no-op and not crash.
  wl::DisplayHandle dh;
  dh.Disconnect();
  EXPECT_TRUE(dh.IsNull());
}

TEST(DisplayHandle, RepeatedDisconnectIsSafe) {
  // Calling Disconnect() multiple times on a null handle must not crash.
  wl::DisplayHandle dh;
  dh.Disconnect();
  dh.Disconnect();
  EXPECT_TRUE(dh.IsNull());
}

TEST(DisplayHandle, RoundtripUsesOneDeadlineAcrossCallbacks) {
  int pair[2];
  ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, pair), 0);
  auto* display = wl_display_connect_to_fd(pair[0]);
  ASSERT_NE(display, nullptr);
  const auto cleanup = wl::ScopeExit{[&] {
    wl_display_disconnect(display);
    close(pair[1]);
  }};
  // Delay dispatch of the sync marker behind an unrelated callback.
  auto* other = wl_display_sync(display);
  ASSERT_NE(other, nullptr);
  const auto destroy = wl::ScopeExit{[&] { wl_callback_destroy(other); }};
  bool called = false;
  static constexpr wl_callback_listener listener{
      [](void* data, wl_callback*, uint32_t) {
        *static_cast<bool*>(data) = true;
        usleep(60000);
      }};
  ASSERT_EQ(wl_callback_add_listener(other, &listener, &called), 0);
  // wl_callback.done for the first two objects on a new connection.
  const uint32_t replies[] = {2, 12u << 16, 1, 3, 12u << 16, 2};
  ASSERT_EQ(write(pair[1], replies, sizeof(replies)),
            static_cast<ssize_t>(sizeof(replies)));
  EXPECT_FALSE(wl::RoundtripWithTimeout(display, 30));
  EXPECT_TRUE(called);
}

TEST(DisplayHandle, RoundtripAcceptsPromptReply) {
  int pair[2];
  ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, pair), 0);
  auto* display = wl_display_connect_to_fd(pair[0]);
  ASSERT_NE(display, nullptr);
  const uint32_t reply[] = {2, 12u << 16, 1};
  EXPECT_EQ(write(pair[1], reply, sizeof(reply)),
            static_cast<ssize_t>(sizeof(reply)));
  EXPECT_TRUE(wl::RoundtripWithTimeout(display, 200));
  wl_display_disconnect(display);
  close(pair[1]);
}
