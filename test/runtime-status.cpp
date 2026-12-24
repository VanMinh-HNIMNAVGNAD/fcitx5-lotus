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

    std::map<std::string, std::string> decode(DBusMessage* message) {
        std::map<std::string, std::string> result;
        DBusMessageIter                    root{};
        DBusMessageIter                    array{};
        if (!check("status signature", message && dbus_message_has_signature(message, "a{sv}") && dbus_message_iter_init(message, &root))) {
            return result;
        }
        dbus_message_iter_recurse(&root, &array);
        while (dbus_message_iter_get_arg_type(&array) == DBUS_TYPE_DICT_ENTRY) {
            DBusMessageIter entry{};
            DBusMessageIter value{};
            const char*     key = nullptr;
            dbus_message_iter_recurse(&array, &entry);
            dbus_message_iter_get_basic(&entry, &key);
            dbus_message_iter_next(&entry);
            dbus_message_iter_recurse(&entry, &value);
            const auto     type = dbus_message_iter_get_arg_type(&value);
            DBusBasicValue data{};
            dbus_message_iter_get_basic(&value, &data);
            switch (type) {
                case DBUS_TYPE_UINT32: result[key] = "u" + std::to_string(data.u32); break;
                case DBUS_TYPE_INT32: result[key] = "i" + std::to_string(data.i32); break;
                case DBUS_TYPE_STRING: result[key] = std::string("s") + data.str; break;
                case DBUS_TYPE_BOOLEAN: result[key] = data.bool_val ? "b1" : "b0"; break;
                default: check("unexpected field type", false);
            }
            dbus_message_iter_next(&array);
        }
        return result;
    }
} // namespace

int main() {
    LotusRuntime service;
    check("offline provider", dbus_message_is_error(call(service, "GetStatus").get(), DBUS_ERROR_UNKNOWN_METHOD));
    fcitx::RuntimeStatus status{
        .selectedMode = fcitx::LotusMode::SuperSmooth, .activeMode = fcitx::LotusMode::Preedit, .backend = fcitx::DeliveryRoute::Uinput, .reason = "unavailable"};
    service.status = [&status] { return status; };
    const std::map<std::string, std::string> expected{{"version", "u1"},         {"selectedMode", "i3"}, {"activeMode", "i5"},      {"backend", "suinput"},
                                                      {"uinputAvailable", "b0"}, {"autoMode", "b0"},     {"reason", "sunavailable"}};
    check("complete status with explicit false", decode(call(service, "GetStatus").get()) == expected);
    status.uinputAvailable = true;
    status.reason.clear();
    const auto fields = decode(call(service, "GetStatus").get());
    check("new snapshot after reconnect", fields.at("uinputAvailable") == "b1" && fields.at("reason") == "s");
    check("unknown object", dbus_message_is_error(call(service, "GetStatus", "/Other").get(), DBUS_ERROR_UNKNOWN_OBJECT));
    check("reject arguments", dbus_message_is_error(call(service, "GetStatus", LotusRuntime::kPath, true).get(), DBUS_ERROR_INVALID_ARGS));
    check("unknown call", dbus_message_is_error(call(service, "SetStatus").get(), DBUS_ERROR_UNKNOWN_METHOD));
    fcitx::DeliveryDiagnostics stats;
    stats.drop(3);
    service.readDiagnostics  = [&stats] { return stats.json(); };
    service.clearDiagnostics = [&stats] { stats.clear(); };
    const auto  report       = call(service, "GetDiagnostics");
    const char* json         = nullptr;
    check("preview as JSON", dbus_message_get_args(report.get(), nullptr, DBUS_TYPE_STRING, &json, DBUS_TYPE_INVALID) && stats.json() == json);
    const auto  cleared = call(service, "ClearDiagnostics");
    dbus_bool_t ok      = FALSE;
    check("clear returns true", dbus_message_get_args(cleared.get(), nullptr, DBUS_TYPE_BOOLEAN, &ok, DBUS_TYPE_INVALID) && ok);
    check("fresh snapshot", stats.json() == fcitx::DeliveryDiagnostics{}.json());
    return checkExitCode("Lotus runtime v1: status, diagnostics and errors passed");
}
