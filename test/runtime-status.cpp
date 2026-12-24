// SPDX-License-Identifier: GPL-3.0-or-later
/**
 * @file runtime-status.cpp
 * @brief Verify the public D-Bus contract with libdbus messages and no desktop session.
 */
#include "lotus-runtime.h"
#include "lotus-diagnostics.h"
#include "test-utils.h"

#include <map>
#include <string>

namespace {
    using fcitx::LotusRuntime;

    DbusMessagePtr call(const LotusRuntime& service, const char* method, const char* path = LotusRuntime::kPath, bool argument = false) {
        DbusMessagePtr message(dbus_message_new_method_call(LotusRuntime::kService, path, LotusRuntime::kInterface, method));
        dbus_message_set_serial(message.get(), 42);
        if (argument) {
            const dbus_uint32_t value = 1;
            dbus_message_append_args(message.get(), DBUS_TYPE_UINT32, &value, DBUS_TYPE_INVALID);
        }
        return service.replyTo(message.get());
    }

    bool isError(const DbusMessagePtr& reply, const char* name) {
        return dbus_message_is_error(reply.get(), name) != FALSE;
    }

    std::map<std::string, std::string> decode(DBusMessage* message) {
        std::map<std::string, std::string> result;
        DBusMessageIter                    root{};
        DBusMessageIter                    array{};
        if (!check("status signature", message != nullptr && dbus_message_has_signature(message, "a{sv}") != FALSE && dbus_message_iter_init(message, &root) != FALSE)) {
            return result;
        }
        dbus_message_iter_recurse(&root, &array);
        while (dbus_message_iter_get_arg_type(&array) == DBUS_TYPE_DICT_ENTRY) {
            DBusMessageIter entry{};
            DBusMessageIter value{};
            const char*     key = nullptr;
            dbus_message_iter_recurse(&array, &entry);
            dbus_message_iter_get_basic(&entry, static_cast<void*>(&key));
            dbus_message_iter_next(&entry);
            dbus_message_iter_recurse(&entry, &value);
            const auto     type = dbus_message_iter_get_arg_type(&value);
            DBusBasicValue data{};
            dbus_message_iter_get_basic(&value, &data);
            switch (type) {
                case DBUS_TYPE_UINT32: result[key] = "u" + std::to_string(data.u32); break;
                case DBUS_TYPE_INT32: result[key] = "i" + std::to_string(data.i32); break;
                case DBUS_TYPE_STRING: result[key] = std::string("s") + data.str; break;
                case DBUS_TYPE_BOOLEAN: result[key] = data.bool_val != FALSE ? "b1" : "b0"; break;
                default: check("unexpected field type", false);
            }
            dbus_message_iter_next(&array);
        }
        return result;
    }
} // namespace

int main() {
    LotusRuntime service;
    check("offline provider", isError(call(service, "GetStatus"), DBUS_ERROR_UNKNOWN_METHOD));
    fcitx::RuntimeStatus status{
        .selectedMode = fcitx::LotusMode::SuperSmooth, .activeMode = fcitx::LotusMode::Preedit, .backend = fcitx::DeliveryRoute::Uinput, .reason = "unavailable"};
    const auto snapshot = [&status] { return status; };
    service.setHandlers({.status = snapshot, .readDiagnostics = {}, .clearDiagnostics = {}});
    const std::map<std::string, std::string> expected{{"version", "u1"},         {"selectedMode", "i3"}, {"activeMode", "i5"},      {"backend", "suinput"},
                                                      {"uinputAvailable", "b0"}, {"autoMode", "b0"},     {"reason", "sunavailable"}};
    check("complete status with explicit false", decode(call(service, "GetStatus").get()) == expected);
    status.uinputAvailable = true;
    status.reason.clear();
    const auto fields = decode(call(service, "GetStatus").get());
    check("new snapshot after reconnect", fields.at("uinputAvailable") == "b1" && fields.at("reason") == "s");
    check("unknown object", isError(call(service, "GetStatus", "/Other"), DBUS_ERROR_UNKNOWN_OBJECT));
    check("reject arguments", isError(call(service, "GetStatus", LotusRuntime::kPath, true), DBUS_ERROR_INVALID_ARGS));
    check("unknown call", isError(call(service, "SetStatus"), DBUS_ERROR_UNKNOWN_METHOD));
    check("diagnostics without a handler", isError(call(service, "GetDiagnostics"), DBUS_ERROR_UNKNOWN_METHOD));
    fcitx::DeliveryDiagnostics stats;
    stats.drop(3);
    service.setHandlers({.status = snapshot, .readDiagnostics = [&stats] { return stats.json(); }, .clearDiagnostics = [&stats] { stats.clear(); }});
    const auto  report = call(service, "GetDiagnostics");
    const char* json   = nullptr;
    check("preview as JSON", dbus_message_get_args(report.get(), nullptr, DBUS_TYPE_STRING, &json, DBUS_TYPE_INVALID) != FALSE && stats.json() == json);
    const auto  cleared = call(service, "ClearDiagnostics");
    dbus_bool_t ok      = FALSE;
    check("clear returns true", dbus_message_get_args(cleared.get(), nullptr, DBUS_TYPE_BOOLEAN, &ok, DBUS_TYPE_INVALID) != FALSE && ok != FALSE);
    check("fresh snapshot", stats.json() == fcitx::DeliveryDiagnostics{}.json());
    return checkExitCode("Lotus runtime v1: status, diagnostics and errors passed");
}
