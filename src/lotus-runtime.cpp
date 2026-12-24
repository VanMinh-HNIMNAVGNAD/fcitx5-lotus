// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file lotus-runtime.cpp
 * @brief Typed, read-only Lotus status on the session bus.
 */
#include "lotus-runtime.h"

#include <array>
#include <utility>

namespace fcitx {
    namespace {
        /// @brief Converts the boolean of libdbus.
        bool ok(dbus_bool_t result) {
            return result != FALSE;
        }

        bool field(DBusMessageIter& fields, const char* name, int type, const void* value) {
            DBusMessageIter           entry{};
            DBusMessageIter           variant{};
            const std::array<char, 2> signature{static_cast<char>(type), '\0'};
            return ok(dbus_message_iter_open_container(&fields, DBUS_TYPE_DICT_ENTRY, nullptr, &entry)) &&
                ok(dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, static_cast<const void*>(&name))) &&
                ok(dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, signature.data(), &variant)) && ok(dbus_message_iter_append_basic(&variant, type, value)) &&
                ok(dbus_message_iter_close_container(&entry, &variant)) && ok(dbus_message_iter_close_container(&fields, &entry));
        }

        bool appendStatus(DBusMessage* message, const RuntimeStatus& status) {
            DBusMessageIter body{};
            DBusMessageIter fields{};
            dbus_message_iter_init_append(message, &body);
            const dbus_uint32_t version   = 1;
            const dbus_int32_t  selected  = modeToInt(status.selectedMode);
            const dbus_int32_t  active    = modeToInt(status.activeMode);
            const auto*         backend   = routeName(status.backend);
            const dbus_bool_t   available = status.uinputAvailable ? TRUE : FALSE;
            const dbus_bool_t   automatic = status.autoMode ? TRUE : FALSE;
            const auto*         reason    = status.reason.c_str();
            return ok(dbus_message_iter_open_container(&body, DBUS_TYPE_ARRAY, "{sv}", &fields)) && field(fields, "version", DBUS_TYPE_UINT32, &version) &&
                field(fields, "selectedMode", DBUS_TYPE_INT32, &selected) && field(fields, "activeMode", DBUS_TYPE_INT32, &active) &&
                field(fields, "backend", DBUS_TYPE_STRING, static_cast<const void*>(&backend)) && field(fields, "uinputAvailable", DBUS_TYPE_BOOLEAN, &available) &&
                field(fields, "autoMode", DBUS_TYPE_BOOLEAN, &automatic) && field(fields, "reason", DBUS_TYPE_STRING, static_cast<const void*>(&reason)) &&
                ok(dbus_message_iter_close_container(&body, &fields));
        }
    } // namespace

    const char* routeName(DeliveryRoute route) {
        switch (route) {
            case DeliveryRoute::AppHook: return "apphook";
            case DeliveryRoute::Wayland: return "wayland";
            case DeliveryRoute::X11: return "x11";
            case DeliveryRoute::Uinput: return "uinput";
            case DeliveryRoute::Surrounding: return "surrounding";
            case DeliveryRoute::None: return "none";
        }
        return "none";
    }

    int LotusRuntime::open() {
        dbusEnsureThreadsInitialised();
        connection_.reset();
        DbusErrorGuard    error;
        DbusConnectionPtr bus(dbus_bus_get_private(DBUS_BUS_SESSION, error.get()), DbusConnectionDeleter{.isPrivate = true});
        if (!bus) {
            return -1;
        }
        dbus_connection_set_exit_on_disconnect(bus.get(), FALSE);
        int fd = -1;
        if (!ok(dbus_connection_get_unix_fd(bus.get(), &fd)) ||
            dbus_bus_request_name(bus.get(), kService, DBUS_NAME_FLAG_DO_NOT_QUEUE, error.get()) != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER) {
            return -1;
        }
        connection_ = std::move(bus);
        return fd;
    }

    bool LotusRuntime::process() {
        if (!connection_ || !ok(dbus_connection_read_write(connection_.get(), 0))) {
            return false;
        }
        while (DbusMessagePtr request{dbus_connection_pop_message(connection_.get())}) {
            if (auto reply = replyTo(request.get()); reply && !ok(dbus_message_get_no_reply(request.get()))) {
                dbus_connection_send(connection_.get(), reply.get(), nullptr);
            }
        }
        return ok(dbus_connection_read_write(connection_.get(), 0));
    }

    void LotusRuntime::setHandlers(RuntimeHandlers handlers) {
        handlers_ = std::move(handlers);
    }

    DbusMessagePtr LotusRuntime::replyTo(DBusMessage* request) const {
        if (request == nullptr || dbus_message_get_type(request) != DBUS_MESSAGE_TYPE_METHOD_CALL) {
            return nullptr;
        }
        if (!ok(dbus_message_has_path(request, kPath))) {
            return DbusMessagePtr(dbus_message_new_error(request, DBUS_ERROR_UNKNOWN_OBJECT, "Unknown object"));
        }
        if (!ok(dbus_message_has_signature(request, ""))) {
            return DbusMessagePtr(dbus_message_new_error(request, DBUS_ERROR_INVALID_ARGS, "Expected no arguments"));
        }
        DbusMessagePtr reply(dbus_message_new_method_return(request));
        if (!reply) {
            return nullptr;
        }
        if (ok(dbus_message_is_method_call(request, kInterface, "GetStatus")) && handlers_.status) {
            if (appendStatus(reply.get(), handlers_.status())) {
                return reply;
            }
            return nullptr;
        }
        if (ok(dbus_message_is_method_call(request, kInterface, "GetDiagnostics")) && handlers_.readDiagnostics) {
            const auto  json = handlers_.readDiagnostics();
            const auto* text = json.c_str();
            if (ok(dbus_message_append_args(reply.get(), DBUS_TYPE_STRING, &text, DBUS_TYPE_INVALID))) {
                return reply;
            }
            return nullptr;
        }
        if (ok(dbus_message_is_method_call(request, kInterface, "ClearDiagnostics")) && handlers_.clearDiagnostics) {
            handlers_.clearDiagnostics();
            const dbus_bool_t cleared = TRUE;
            if (ok(dbus_message_append_args(reply.get(), DBUS_TYPE_BOOLEAN, &cleared, DBUS_TYPE_INVALID))) {
                return reply;
            }
            return nullptr;
        }
        if (ok(dbus_message_is_method_call(request, DBUS_INTERFACE_INTROSPECTABLE, "Introspect"))) {
            constexpr auto xml = R"(<node><interface name="org.fcitx.Fcitx5.Lotus1">
<method name="GetStatus"><arg type="a{sv}" direction="out"/></method>
<method name="GetDiagnostics"><arg type="s" direction="out"/></method>
<method name="ClearDiagnostics"><arg type="b" direction="out"/></method>
</interface></node>)";
            if (ok(dbus_message_append_args(reply.get(), DBUS_TYPE_STRING, &xml, DBUS_TYPE_INVALID))) {
                return reply;
            }
            return nullptr;
        }
        return DbusMessagePtr(dbus_message_new_error(request, DBUS_ERROR_UNKNOWN_METHOD, "Unknown method"));
    }
} // namespace fcitx
