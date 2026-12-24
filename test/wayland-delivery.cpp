// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file wayland-delivery.cpp
 * @brief Drives the Wayland virtual keyboard against a private compositor that can drop the client mid-burst.
 *
 * A burst that fails after its first key may already have deleted text. Replaying it through uinput would delete the
 * text twice, while a dead connection noticed before the first key must still fall back. An application hook that
 * refuses the burst hands the same replacement to the virtual keyboard, which must finish it exactly once.
 */
#include "apphook/lotus-apphook-protocol.h"
#include "engine-fixture.h"
#include "kb-socket-listener.h"
#include "virtual-keyboard-unstable-v1-server-protocol.h"

#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

#include <linux/input-event-codes.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#include <wayland-server.h>

namespace {
    constexpr const char* kSocketName = "lotus-test-wayland";

    /// @brief Minimal compositor: one seat, the virtual keyboard manager and a key counter.
    class FakeCompositor {
      public:
        FakeCompositor() : display_(wl_display_create()) {
            if (display_ == nullptr || wl_display_add_socket(display_, kSocketName) != 0) {
                return;
            }
            wl_global_create(display_, &wl_seat_interface, 1, this, bindSeat);
            wl_global_create(display_, &zwp_virtual_keyboard_manager_v1_interface, 1, this, bindManager);
            thread_ = std::thread([this] {
                while (!stop_.load()) {
                    wl_event_loop_dispatch(wl_display_get_event_loop(display_), 5);
                    wl_display_flush_clients(display_);
                }
            });
        }

        ~FakeCompositor() {
            stop_.store(true);
            if (thread_.joinable()) {
                thread_.join();
            }
            if (display_ != nullptr) {
                wl_display_destroy_clients(display_);
                wl_display_destroy(display_);
            }
        }

        FakeCompositor(const FakeCompositor&)            = delete;
        FakeCompositor& operator=(const FakeCompositor&) = delete;
        FakeCompositor(FakeCompositor&&)                 = delete;
        FakeCompositor&    operator=(FakeCompositor&&)   = delete;

        [[nodiscard]] bool valid() const {
            return thread_.joinable();
        }

        /// @brief Disconnects the client right after the next key press was applied.
        void dropClientAfterNextKey() {
            dropNext_.store(true);
        }

        /// @brief Returns and resets the BackSpace presses seen so far.
        int takeBackspaces() {
            return backspaces_.exchange(0);
        }

        /// @brief Returns and resets the text presses seen so far.
        int takeText() {
            return text_.exchange(0);
        }

      private:
        static void destroyResource(wl_client* /*client*/, wl_resource* resource) {
            wl_resource_destroy(resource);
        }

        static void key(wl_client* client, wl_resource* resource, uint32_t /*time*/, uint32_t key, uint32_t state) {
            auto* self = static_cast<FakeCompositor*>(wl_resource_get_user_data(resource));
            if (state != WL_KEYBOARD_KEY_STATE_PRESSED) {
                return;
            }
            ++(key == KEY_BACKSPACE ? self->backspaces_ : self->text_);
            if (self->dropNext_.exchange(false)) {
                wl_client_post_implementation_error(client, "%s", "dropped by the test");
            }
        }

        static void createKeyboard(wl_client* client, wl_resource* manager, wl_resource* /*seat*/, uint32_t id) {
            static const struct zwp_virtual_keyboard_v1_interface kKeyboard = {
                .keymap    = [](wl_client*, wl_resource*, uint32_t, int32_t fd, uint32_t) { close(fd); },
                .key       = key,
                .modifiers = [](wl_client*, wl_resource*, uint32_t, uint32_t, uint32_t, uint32_t) {},
                .destroy   = destroyResource,
            };
            wl_resource_set_implementation(wl_resource_create(client, &zwp_virtual_keyboard_v1_interface, 1, id), &kKeyboard, wl_resource_get_user_data(manager), nullptr);
        }

        static void bindManager(wl_client* client, void* data, uint32_t /*version*/, uint32_t id) {
            static const struct zwp_virtual_keyboard_manager_v1_interface kManager = {.create_virtual_keyboard = createKeyboard};
            wl_resource_set_implementation(wl_resource_create(client, &zwp_virtual_keyboard_manager_v1_interface, 1, id), &kManager, data, nullptr);
        }

        static void bindSeat(wl_client* client, void* data, uint32_t /*version*/, uint32_t id) {
            // The addon only asks for the keyboard; a resource without a keymap is a valid answer.
            static const struct wl_seat_interface kSeat = {
                .get_pointer  = [](wl_client*, wl_resource*, uint32_t) {},
                .get_keyboard = [](wl_client* owner, wl_resource*, uint32_t keyboard) { wl_resource_create(owner, &wl_keyboard_interface, 1, keyboard); },
                .get_touch    = [](wl_client*, wl_resource*, uint32_t) {},
                .release      = destroyResource,
            };
            wl_resource_set_implementation(wl_resource_create(client, &wl_seat_interface, 1, id), &kSeat, data, nullptr);
        }

        wl_display*       display_ = nullptr;
        std::thread       thread_;
        std::atomic<bool> stop_{false};
        std::atomic<bool> dropNext_{false};
        std::atomic<int>  backspaces_{0};
        std::atomic<int>  text_{0};
    };

    /// @brief Runs the engine's event loop until the condition holds or two seconds pass. The loop cannot be reused.
    void runUntil(TestInstance& fixture, const std::function<bool()>& done) {
        auto&      loop     = fixture.instance.eventLoop();
        const auto deadline = fcitx::now(CLOCK_MONOTONIC) + 2000000;
        const auto poll     = loop.addTimeEvent(CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + 5000, 0, [&](fcitx::EventSourceTime* source, uint64_t) {
            if (done() || fcitx::now(CLOCK_MONOTONIC) > deadline) {
                loop.exit();
                return false;
            }
            source->setNextInterval(5000);
            source->setOneShot();
            return true;
        });
        loop.exec();
    }

    /**
     * @brief Stands in for the preloaded library of a focused application and refuses every burst.
     *
     * The addon rejects peers from its own process, so the hook lives in a child that is driven over a socket pair.
     * Construct it before any thread starts.
     */
    class RefusingHook {
      public:
        RefusingHook() {
            std::array<int, 2> pair{-1, -1};
            if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair.data()) != 0) {
                return;
            }
            control_.reset(pair[0]);
            FdGuard child(pair[1]);
            pid_ = fork();
            if (pid_ == 0) {
                control_.reset();
                serve(child.get());
                _exit(0);
            }
        }

        ~RefusingHook() {
            control_.reset();
            if (pid_ > 0) {
                waitpid(pid_, nullptr, 0);
            }
        }

        RefusingHook(const RefusingHook&)             = delete;
        RefusingHook& operator=(const RefusingHook&)  = delete;
        RefusingHook(RefusingHook&&)                  = delete;
        RefusingHook&       operator=(RefusingHook&&) = delete;

        [[nodiscard]] pid_t pid() const {
            return pid_;
        }

        /// @brief Connects and announces focus. False when the socket belongs to the desktop's own Fcitx.
        bool connectToEngine() {
            return tell('c') && hear() == 'c';
        }

        /// @brief Waits until the engine has offered a burst. It gets no answer before refuse().
        bool receiveBurst() {
            return hear() == 'e';
        }

        void refuse() {
            check("hook receives the refusal order", tell('r'));
        }

      private:
        [[nodiscard]] bool tell(char command) const {
            return send(control_.get(), &command, 1, MSG_NOSIGNAL) == 1;
        }

        [[nodiscard]] char hear() const {
            pollfd ready{.fd = control_.get(), .events = POLLIN, .revents = 0};
            char   answer = 0;
            return poll(&ready, 1, 5000) > 0 && recv(control_.get(), &answer, 1, 0) == 1 ? answer : '\0';
        }

        static void serve(int control) {
            using namespace lotus::apphook;
            char command = 0;
            if (recv(control, &command, 1, 0) != 1) {
                return;
            }
            FdGuard     fd(socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0));
            sockaddr_un address{};
            socklen_t   size = 0;
            ucred       peer{};
            socklen_t   peerSize = sizeof(peer);
            // The address is shared per user: never announce anything to the desktop's own Fcitx.
            if (!fd.isValid() || !socketAddress(address, size) || connect(fd.get(), reinterpret_cast<const sockaddr*>(&address), size) != 0 ||
                getsockopt(fd.get(), SOL_SOCKET, SO_PEERCRED, &peer, &peerSize) != 0 || peer.pid != getppid()) {
                (void)send(control, "n", 1, MSG_NOSIGNAL);
                return;
            }
            Response ready{};
            ready.type     = ResponseKind::Ready;
            ready.reserved = kReadyFocused;
            (void)send(fd.get(), &ready, sizeof(ready), MSG_NOSIGNAL);
            (void)send(control, "c", 1, MSG_NOSIGNAL);
            Request request{};
            if (recv(fd.get(), &request, sizeof(request), 0) < static_cast<ssize_t>(kRequestHeaderSize) || request.type != Command::Emit) {
                return;
            }
            (void)send(control, "e", 1, MSG_NOSIGNAL);
            if (recv(control, &command, 1, 0) != 1) {
                return;
            }
            Response reply{};
            reply.type      = ResponseKind::Complete;
            reply.status    = -EAGAIN;
            reply.requestId = request.requestId;
            (void)send(fd.get(), &reply, sizeof(reply), MSG_NOSIGNAL);
            (void)recv(control, &command, 1, 0);
        }

        FdGuard control_;
        pid_t   pid_ = -1;
    };

    void configure(fcitx::LotusEngine& engine, const char* mode) {
        fcitx::RawConfig config;
        config.setValueByPath("Mode", mode);
        config.setValueByPath("InputMethod", "Telex");
        config.setValueByPath("PreferVirtualKeyboard", "True");
        // Without an installed dictionary every word would be restored to its raw keys at the period.
        config.setValueByPath("AutoNonVnRestore", "False");
        engine.setConfig(config);
    }

    /// @brief A refused Smooth burst must delete and type once, then release the key typed meanwhile.
    void checkRefusedHook(RefusingHook& hook) {
        FakeCompositor compositor;
        if (!check("second compositor started", compositor.valid())) {
            return;
        }
        TestInstance       fixture;
        fcitx::LotusEngine engine(&fixture.instance);
        configure(engine, "Uinput (Smooth)");
        if (!hook.connectToEngine()) {
            std::cout << "refused hook: skipped, another Fcitx owns the hook socket\n";
            return;
        }
        for (int i = 0; i < 400 && engine.appHookPid() != hook.pid(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        if (!check("hook registered", engine.appHookPid() == hook.pid())) {
            return;
        }
        const fcitx::InputMethodEntry entry("lotus", "Lotus", "vi", "lotus");
        TestInputContext              context(&fixture.instance, "wayland-delivery");
        context.setFrontendName("wayland");
        gainFocus(engine, entry, context);
        for (const auto symbol : {FcitxKey_l, FcitxKey_a, FcitxKey_n, FcitxKey_g}) {
            check("plain letter", sendKey(engine, entry, context, symbol, false));
        }
        check("tone key", sendKey(engine, entry, context, FcitxKey_f, true));
        check("burst offered to the hook", hook.receiveBurst());
        check("key typed while the hook decides", sendKey(engine, entry, context, FcitxKey_period, true));
        hook.refuse();
        const auto committed = [&] {
            std::string text;
            for (const auto& commit : context.commits()) {
                text += commit;
            }
            return text;
        };
        // The hook route commits the anchor itself. The period only ends the word.
        const std::string anchor = "\u202F";
        runUntil(fixture, [&] { return committed() == anchor + "."; });
        check("fallback deletes the changed letters and one anchor", compositor.takeBackspaces() == 4);
        check("fallback types the changed letters without a second anchor", compositor.takeText() == 3);
        if (committed() != anchor + ".") {
            reportFailure("release the queued key", "anchor and '.'", commitList(context), "a key typed while the hook decided must not stay queued");
        }
    }

    /// @brief Types "ang" and the Telex tone key, which replaces the three letters.
    bool typeReplacement(TestInstance& fixture, fcitx::LotusEngine& engine) {
        const fcitx::InputMethodEntry entry("lotus", "Lotus", "vi", "lotus");
        TestInputContext              context(&fixture.instance, "wayland-delivery");
        context.setFrontendName("wayland");
        gainFocus(engine, entry, context);
        for (const auto symbol : {FcitxKey_a, FcitxKey_n, FcitxKey_g}) {
            if (!sendKey(engine, entry, context, symbol, false, "plain letters must reach the application")) {
                return false;
            }
        }
        const bool accepted = sendKey(engine, entry, context, FcitxKey_f, true, "the tone key must start the replacement");
        loseFocus(engine, entry, context);
        return accepted;
    }
} // namespace

int main() {
    RefusingHook hook;
    configureTestPaths("fcitx5-lotus-wayland-delivery");
    const auto runtimeDir = std::filesystem::temp_directory_path() / ("lotus-wl-" + std::to_string(getpid()));
    std::filesystem::create_directories(runtimeDir);
    std::filesystem::permissions(runtimeDir, std::filesystem::perms::owner_all);
    setenv("XDG_RUNTIME_DIR", runtimeDir.c_str(), 1);
    setenv("WAYLAND_DISPLAY", kSocketName, 1);

    {
        auto compositor = std::make_unique<FakeCompositor>();
        if (!check("private compositor started", compositor->valid())) {
            return 1;
        }
        TestInstance       fixture;
        fcitx::LotusEngine engine(&fixture.instance);
        configure(engine, "Uinput (Super Smooth)");
        KbSocketListener uinput;
        if (!uinput.valid()) {
            return 1;
        }
        KbMsg request{};

        check("complete burst", typeReplacement(fixture, engine));
        check("complete burst deletes once", compositor->takeBackspaces() == 3);
        check("complete burst types the word", compositor->takeText() == 3);
        check("complete burst does not use uinput", !uinput.tryReceive(request));

        compositor->dropClientAfterNextKey();
        check("interrupted burst", typeReplacement(fixture, engine));
        check("one key was applied before the loss", compositor->takeBackspaces() == 1);
        check("an uncertain burst is never replayed", !uinput.tryReceive(request));
        compositor->takeText();

        check("next word", typeReplacement(fixture, engine));
        check("next word reconnects to the compositor", compositor->takeBackspaces() == 3);
        check("next word does not use uinput", !uinput.tryReceive(request));

        compositor.reset();
        check("word without compositor", typeReplacement(fixture, engine));
        check("a loss noticed before the first key falls back once", uinput.tryReceive(request) && request.op == KbOp::Backspace && request.count == 3);
    }
    checkRefusedHook(hook);
    std::filesystem::remove_all(runtimeDir);
    return checkExitCode("wayland delivery: complete, interrupted, reconnected and rejected bursts passed");
}
