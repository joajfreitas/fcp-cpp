#include <gtest/gtest.h>
#include <pybind11/embed.h>

#include "candata.h"
#include "fcp.hpp"
#include "fcp_device.hpp"
#include "fcp_enum.hpp"
#include "fcp_message.hpp"

#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

/*
 * The tests load `test_fcp.fcp` (FCP v3 DSL). Its layout is:
 *
 *   enum Result { Success, Failure }      -> Success = 0, Failure = 1
 *   enum Mode   { Idle, Run, Brake }      -> Idle = 0, Run = 1, Brake = 2
 *   (no explicit values in the file, so enumerators count up from 0)
 *
 *   device interface
 *     can   : MotorStatus  (id 10)  speed:u16@0 torque:i16@16 temperature:u8@32
 *             MotorMode    (id 11)  mode:enum(2 bits)@0
 *             rpc request_id 100 / response_id 101, service MotorControl
 *   device master
 *     can   : Heartbeat    (id 20)  counter:u8@0 uptime:u32@8
 *             rpc request_id 200 / response_id 201, service MotorControl
 *     can2b : ExtendedInfo (id 4660, extended frame)  serial:u32@0
 *   device silent
 *     can   : SilentStatus (id 30)  flag:u8@0   (no rpc, no services)
 *
 *   service MotorControl @0
 *     Move(MoveArgs)    @0 -> ResultValue   MoveArgs: target:u16@16 speed:u16@32
 *                                                      flags:u8@48  (after the
 *                                                      16 bit service/method header)
 *     SetMode(MotorMode)@1 -> ResultValue   mode:enum@16
 *     Stop              @2 -> ResultValue   (no input)
 *     ResultValue: value:enum(1 bit)@16
 *
 * Every rpc frame starts with: service_id (bits 0-7) | method_id (bits 8-15).
 *
 * Path of the fcp file: override with -DFCP_TEST_FILE="..." at compile time.
 */
#ifndef FCP_TEST_FILE
#define FCP_TEST_FILE "test_fcp.fcp"
#endif

/* Message ids */
static constexpr uint32_t MOTOR_STATUS_ID = 10;
static constexpr uint32_t MOTOR_MODE_ID = 11;
static constexpr uint32_t HEARTBEAT_ID = 20;
static constexpr uint32_t SILENT_STATUS_ID = 30;
static constexpr uint32_t EXTENDED_INFO_ID = 4660;

/* RPC ids */
static constexpr uint32_t INTERFACE_REQ_ID = 100;
static constexpr uint32_t INTERFACE_RES_ID = 101;
static constexpr uint32_t MASTER_REQ_ID = 200;
static constexpr uint32_t MASTER_RES_ID = 201;

/* Service / method ids */
static constexpr uint8_t MOTOR_CONTROL_ID = 0;
static constexpr uint8_t MOVE_ID = 0;
static constexpr uint8_t SET_MODE_ID = 1;
static constexpr uint8_t STOP_ID = 2;

/* Values used by the tests */
static constexpr double SPEED = 1000; /* 0x03E8 */
static constexpr double TORQUE = -250; /* 0xFF06 as i16 */
static constexpr double TEMPERATURE = 75; /* 0x4B */
static constexpr double MODE_IDLE = 0;
static constexpr double MODE_RUN = 1;
static constexpr double RESULT_SUCCESS = 0;
static constexpr double RESULT_FAILURE = 1;
static constexpr double MODE_BRAKE = 2;
static constexpr double MOVE_TARGET = 0x1234;
static constexpr double MOVE_SPEED = 0x0A0B;
static constexpr double MOVE_FLAGS = 0x7F;
static constexpr double SERIAL = 0x01020304;

static SignalMap motor_status_signals()
{
    return { { "speed", SPEED }, { "torque", TORQUE }, { "temperature", TEMPERATURE } };
}

static SignalMap move_args_signals()
{
    return { { "target", MOVE_TARGET }, { "speed", MOVE_SPEED }, { "flags", MOVE_FLAGS } };
}

/* Loads the fcp file once for the whole suite (the embedded python interpreter
 * and the parser are slow compared with the encoding itself). */
class FcpTest : public ::testing::Test {
protected:
    static void SetUpTestSuite()
    {
        fcp = new Fcp;
        fcp->decompile(FCP_TEST_FILE);
    }

    static void TearDownTestSuite()
    {
        delete fcp;
        fcp = nullptr;
    }

    static Fcp* fcp;
};

Fcp* FcpTest::fcp = nullptr;

/* ------------------------------------------------------------------------- */
/* decompile / lookups                                                       */
/* ------------------------------------------------------------------------- */

TEST_F(FcpTest, GivenValidFile_WhenDecompiling_AllDevicesAreLoaded)
{
    ASSERT_EQ(fcp->devices.size(), 3u);
    EXPECT_EQ(fcp->devices.count("interface"), 1u);
    EXPECT_EQ(fcp->devices.count("master"), 1u);
    EXPECT_EQ(fcp->devices.count("silent"), 1u);
}

TEST_F(FcpTest, GivenValidFile_WhenDecompiling_AllMessagesAreIndexedBySid)
{
    auto msgs = fcp->get_msgs();

    EXPECT_EQ(msgs.size(), 5u);
    for (uint32_t sid : { MOTOR_STATUS_ID, MOTOR_MODE_ID, HEARTBEAT_ID,
             SILENT_STATUS_ID, EXTENDED_INFO_ID }) {
        EXPECT_EQ(msgs.count(sid), 1u) << "missing sid " << sid;
    }
}

TEST_F(FcpTest, GivenValidFile_WhenDecompiling_MessageLayoutMatchesFile)
{
    FcpMessage* status = fcp->get_msg(MOTOR_STATUS_ID);
    ASSERT_NE(status, nullptr);
    EXPECT_EQ(status->name, "MotorStatus");
    EXPECT_EQ(status->id, MOTOR_STATUS_ID);
    EXPECT_EQ(status->dlc, 5);
    EXPECT_FALSE(status->extended_frame);
    ASSERT_EQ(status->signals_list.size(), 3u);
    EXPECT_EQ(status->signals_list.at("speed")->get_start(), 0);
    EXPECT_EQ(status->signals_list.at("speed")->get_length(), 16);
    EXPECT_EQ(status->signals_list.at("torque")->get_start(), 16);
    EXPECT_EQ(status->signals_list.at("torque")->get_length(), 16);
    EXPECT_EQ(status->signals_list.at("torque")->get_type(), FCP_SIGNED);
    EXPECT_EQ(status->signals_list.at("temperature")->get_start(), 32);
    EXPECT_EQ(status->signals_list.at("temperature")->get_length(), 8);

    FcpMessage* ext = fcp->get_msg(EXTENDED_INFO_ID);
    ASSERT_NE(ext, nullptr);
    EXPECT_TRUE(ext->extended_frame);
}

TEST_F(FcpTest, GivenValidFile_WhenCollectingIds_EveryIdIsUniqueAcrossDevicesAndProtocols)
{
    /* Ids are global: a standard and an extended frame can't share an id, and
     * neither can messages and rpc request/response ids. */
    std::map<uint32_t, std::string> owners;
    size_t total = 0;

    auto claim = [&](uint32_t id, const std::string& what) {
        ++total;
        auto [it, inserted] = owners.emplace(id, what);
        EXPECT_TRUE(inserted) << "id " << id << " used by both '" << it->second
                              << "' and '" << what << "'";
    };

    for (auto& [dev_name, device] : fcp->devices) {
        for (auto& [proto_name, protocol] : device->protocols) {
            for (auto& [msg_name, msg] : protocol->msgs)
                claim(msg->id, dev_name + "." + proto_name + "." + msg_name);
            if (protocol->rpc.has_value()) {
                claim(protocol->rpc->request_id, dev_name + "." + proto_name + ".rpc.request");
                claim(protocol->rpc->response_id, dev_name + "." + proto_name + ".rpc.response");
            }
        }
    }

    /* 5 messages + 2 rpc blocks (request + response each) */
    EXPECT_EQ(total, 9u);
    EXPECT_EQ(owners.size(), total);
}

TEST_F(FcpTest, GivenSid_WhenLookingUpNames_ReturnsOwningDeviceAndMessage)
{
    EXPECT_EQ(fcp->get_dev_name(MOTOR_STATUS_ID), "interface");
    EXPECT_EQ(fcp->get_dev_name(HEARTBEAT_ID), "master");
    EXPECT_EQ(fcp->get_dev_name(SILENT_STATUS_ID), "silent");
    EXPECT_EQ(fcp->get_dev_name(INTERFACE_REQ_ID), "interface");
    EXPECT_EQ(fcp->get_dev_name(MASTER_RES_ID), "master");

    EXPECT_EQ(fcp->get_msg_name(MOTOR_STATUS_ID), "MotorStatus");
    EXPECT_EQ(fcp->get_msg_name(HEARTBEAT_ID), "Heartbeat");
}

TEST_F(FcpTest, GivenUnknownSid_WhenLookingUp_ReturnsNothing)
{
    EXPECT_EQ(fcp->get_dev_name(999), "");
    EXPECT_EQ(fcp->get_msg_name(999), "");
    EXPECT_EQ(fcp->get_msg(999), nullptr);
    EXPECT_EQ(fcp->get_device(999), nullptr);
}

TEST_F(FcpTest, GivenSignalName_WhenGettingSignal_FindsItInMessagesAndMethods)
{
    auto [name, signal] = fcp->get_signal("speed");
    ASSERT_NE(signal, nullptr);
    EXPECT_EQ(name, "speed");

    /* "target" only exists as an argument of the Move method */
    auto [arg_name, arg_signal] = fcp->get_signal("target");
    ASSERT_NE(arg_signal, nullptr);
    EXPECT_EQ(arg_name, "target");

    auto [missing_name, missing_signal] = fcp->get_signal("does_not_exist");
    EXPECT_EQ(missing_signal, nullptr);
}

TEST_F(FcpTest, GivenNonExistentFile_WhenDecompiling_NoDeviceIsLoaded)
{
    Fcp fcp;
    EXPECT_THROW(fcp.decompile("this_file_does_not_exist.fcp"), std::runtime_error);
    EXPECT_TRUE(fcp.devices.empty());
    EXPECT_TRUE(fcp.get_msgs().empty());
}

/* ------------------------------------------------------------------------- */
/* encode_msg / decode_msg                                                   */
/* ------------------------------------------------------------------------- */

TEST_F(FcpTest, GivenValidSignals_WhenEncodingMsg_MessageIdAndDlcMatchTheFile)
{
    std::optional<CanData> msg = fcp->encode_msg("interface", "MotorStatus",
        motor_status_signals(), false);

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_sid(), MOTOR_STATUS_ID);
    EXPECT_EQ(msg->get_dlc(), 5);
    EXPECT_FALSE(msg->is_extended_frame());
}

TEST_F(FcpTest, GivenValidSignals_WhenEncodingMsg_PayloadCarriesEverySignal)
{
    std::optional<CanData> msg = fcp->encode_msg("interface", "MotorStatus",
        motor_status_signals(), false);

    ASSERT_TRUE(msg.has_value());
    /* speed: bits 0-15 | torque: bits 16-31 | temperature: bits 32-39 */
    EXPECT_EQ(msg->get_data(0), 0xE8);
    EXPECT_EQ(msg->get_data(1), 0x03);
    EXPECT_EQ(msg->get_data(2), 0x06);
    EXPECT_EQ(msg->get_data(3), 0xFF);
    EXPECT_EQ(msg->get_data(4), 0x4B);
    EXPECT_EQ(msg->get_data(5), 0x00);
}

TEST_F(FcpTest, GivenEnumSignal_WhenEncodingMsg_PayloadCarriesEnumValue)
{
    std::optional<CanData> msg = fcp->encode_msg("interface", "MotorMode",
        { { "mode", MODE_RUN } }, false);

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_sid(), MOTOR_MODE_ID);
    EXPECT_EQ(msg->get_dlc(), 1);
    EXPECT_EQ(msg->get_data(0), 0x01);
}

TEST_F(FcpTest, GivenEncodedFrame_WhenDecodingMsg_DecodesAllSignals)
{
    std::optional<CanData> msg = fcp->encode_msg("interface", "MotorStatus",
        motor_status_signals(), false);
    ASSERT_TRUE(msg.has_value());

    DecodedMsg decoded = fcp->decode_msg(*msg);

    EXPECT_EQ(decoded.first, std::string("MotorStatus"));
    ASSERT_EQ(decoded.second.count("speed"), 1u);
    ASSERT_EQ(decoded.second.count("torque"), 1u);
    ASSERT_EQ(decoded.second.count("temperature"), 1u);
    EXPECT_EQ(decoded.second["speed"], SPEED);
    EXPECT_EQ(decoded.second["torque"], TORQUE);
    EXPECT_EQ(decoded.second["temperature"], TEMPERATURE);
}

TEST_F(FcpTest, GivenEncodedFrame_WhenDecodingViaFcpMessage_MatchesFcpDecode)
{
    std::optional<CanData> msg = fcp->encode_msg("master", "Heartbeat",
        { { "counter", 9 }, { "uptime", SERIAL } }, false);
    ASSERT_TRUE(msg.has_value());

    FcpMessage* heartbeat = fcp->get_device(HEARTBEAT_ID)->get_message("Heartbeat");
    ASSERT_NE(heartbeat, nullptr);

    DecodedMsg decoded = heartbeat->decode_msg(*msg);
    EXPECT_EQ(decoded.first, std::string("Heartbeat"));
    EXPECT_EQ(decoded.second["counter"], 9.0);
    EXPECT_EQ(decoded.second["uptime"], SERIAL);
}

TEST_F(FcpTest, GivenExtendedProtocol_WhenEncodingMsg_UsesExtendedFrame)
{
    std::optional<CanData> msg = fcp->encode_msg("master", "ExtendedInfo",
        { { "serial", SERIAL } }, true);

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_sid(), EXTENDED_INFO_ID);
    EXPECT_TRUE(msg->is_extended_frame());
    EXPECT_EQ(msg->get_dlc(), 4);
    EXPECT_EQ(msg->get_data(0), 0x04);
    EXPECT_EQ(msg->get_data(1), 0x03);
    EXPECT_EQ(msg->get_data(2), 0x02);
    EXPECT_EQ(msg->get_data(3), 0x01);

    DecodedMsg decoded = fcp->decode_msg(*msg);
    EXPECT_EQ(decoded.first, std::string("ExtendedInfo"));
    EXPECT_EQ(decoded.second["serial"], SERIAL);
}

TEST_F(FcpTest, GivenWrongProtocol_WhenEncodingMsg_ReturnsNoMessage)
{
    /* ExtendedInfo only exists in the can2b protocol, MotorStatus only in can */
    EXPECT_FALSE(fcp->encode_msg("master", "ExtendedInfo", { { "serial", 1 } }, false)
            .has_value());
    EXPECT_FALSE(fcp->encode_msg("interface", "MotorStatus", motor_status_signals(), true)
            .has_value());
}

TEST_F(FcpTest, GivenUnknownDeviceOrMessage_WhenEncodingMsg_ReturnsNoMessage)
{
    EXPECT_FALSE(fcp->encode_msg("unknown_dev", "MotorStatus", motor_status_signals(), false)
            .has_value());
    EXPECT_FALSE(fcp->encode_msg("interface", "UnknownMsg", motor_status_signals(), false)
            .has_value());
    /* message exists, but belongs to another device */
    EXPECT_FALSE(fcp->encode_msg("master", "MotorStatus", motor_status_signals(), false)
            .has_value());
}

TEST_F(FcpTest, GivenUnknownSid_WhenDecodingMsg_Throws)
{
    CanData msg(999, 1, (uint64_t)0);

    EXPECT_THROW(fcp->decode_msg(msg), std::runtime_error);
}

TEST_F(FcpTest, GivenSignalMap_WhenEncodingViaFcpMessage_UsesMessageId)
{
    FcpMessage* status = fcp->get_msg(MOTOR_STATUS_ID);
    ASSERT_NE(status, nullptr);

    CanData msg = status->encode_msg(motor_status_signals());

    EXPECT_EQ(msg.get_sid(), MOTOR_STATUS_ID);

    DecodedMsg decoded = status->decode_msg(msg);
    EXPECT_EQ(decoded.first, std::string("MotorStatus"));
    EXPECT_EQ(decoded.second["speed"], SPEED);
    EXPECT_EQ(decoded.second["torque"], TORQUE);
    EXPECT_EQ(decoded.second["temperature"], TEMPERATURE);
}

/* ------------------------------------------------------------------------- */
/* encode_cmd / decode_cmd (rpc)                                             */
/* ------------------------------------------------------------------------- */

TEST_F(FcpTest, GivenValidRequest_WhenEncodingCmd_MessageIdIsRequestId)
{
    std::optional<CanData> msg = fcp->encode_cmd("interface", "MotorControl", "Move",
        FCP_REQUEST, move_args_signals(), false);

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_sid(), INTERFACE_REQ_ID);
    EXPECT_EQ(msg->get_dlc(), 7);
    EXPECT_FALSE(msg->is_extended_frame());
}

TEST_F(FcpTest, GivenValidRequest_WhenEncodingCmd_PayloadCarriesServiceMethodAndArgs)
{
    std::optional<CanData> msg = fcp->encode_cmd("interface", "MotorControl", "Move",
        FCP_REQUEST, move_args_signals(), false);

    ASSERT_TRUE(msg.has_value());
    /* service_id: bits 0-7 | method_id: bits 8-15 | target: bits 16-31
     * speed: bits 32-47 | flags: bits 48-55                            */
    EXPECT_EQ(msg->get_data(0), MOTOR_CONTROL_ID);
    EXPECT_EQ(msg->get_data(1), MOVE_ID);
    EXPECT_EQ(msg->get_data(2), 0x34);
    EXPECT_EQ(msg->get_data(3), 0x12);
    EXPECT_EQ(msg->get_data(4), 0x0B);
    EXPECT_EQ(msg->get_data(5), 0x0A);
    EXPECT_EQ(msg->get_data(6), 0x7F);
}

TEST_F(FcpTest, GivenValidResponse_WhenEncodingCmd_MessageIdIsResponseId)
{
    std::optional<CanData> msg = fcp->encode_cmd("interface", "MotorControl", "SetMode",
        FCP_RESPONSE, { { "value", RESULT_FAILURE } }, false);

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_sid(), INTERFACE_RES_ID);
    EXPECT_EQ(msg->get_dlc(), 3);
    EXPECT_EQ(msg->get_data(0), MOTOR_CONTROL_ID);
    EXPECT_EQ(msg->get_data(1), SET_MODE_ID);
    EXPECT_EQ(msg->get_data(2), 0x01);
}

TEST_F(FcpTest, GivenMethodWithoutInput_WhenEncodingRequest_OnlyCarriesHeader)
{
    std::optional<CanData> msg = fcp->encode_cmd("interface", "MotorControl", "Stop",
        FCP_REQUEST, {}, false);

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_sid(), INTERFACE_REQ_ID);
    EXPECT_EQ(msg->get_dlc(), 2);
    EXPECT_EQ(msg->get_data(0), MOTOR_CONTROL_ID);
    EXPECT_EQ(msg->get_data(1), STOP_ID);
}

TEST_F(FcpTest, GivenSameServiceOnTwoDevices_WhenEncodingCmd_EachUsesItsOwnRpcIds)
{
    std::optional<CanData> request = fcp->encode_cmd("master", "MotorControl", "Move",
        FCP_REQUEST, move_args_signals(), false);
    std::optional<CanData> response = fcp->encode_cmd("master", "MotorControl", "SetMode",
        FCP_RESPONSE, { { "value", 0 } }, false);

    ASSERT_TRUE(request.has_value());
    ASSERT_TRUE(response.has_value());
    EXPECT_EQ(request->get_sid(), MASTER_REQ_ID);
    EXPECT_EQ(response->get_sid(), MASTER_RES_ID);
}

TEST_F(FcpTest, GivenEncodedRequest_WhenDecodingCmd_DecodesMethodAndAllSignals)
{
    std::optional<CanData> msg = fcp->encode_cmd("interface", "MotorControl", "Move",
        FCP_REQUEST, move_args_signals(), false);
    ASSERT_TRUE(msg.has_value());

    DecodedMsg decoded = fcp->decode_cmd(*msg);

    EXPECT_EQ(decoded.first, std::string("Move"));
    ASSERT_EQ(decoded.second.count("service_id"), 1u);
    ASSERT_EQ(decoded.second.count("method_id"), 1u);
    ASSERT_EQ(decoded.second.count("target"), 1u);
    ASSERT_EQ(decoded.second.count("speed"), 1u);
    ASSERT_EQ(decoded.second.count("flags"), 1u);
    EXPECT_EQ(decoded.second["service_id"], (double)MOTOR_CONTROL_ID);
    EXPECT_EQ(decoded.second["method_id"], (double)MOVE_ID);
    EXPECT_EQ(decoded.second["target"], MOVE_TARGET);
    EXPECT_EQ(decoded.second["speed"], MOVE_SPEED);
    EXPECT_EQ(decoded.second["flags"], MOVE_FLAGS);
}

TEST_F(FcpTest, GivenEncodedResponse_WhenDecodingCmd_UsesTheMethodOutput)
{
    std::optional<CanData> msg = fcp->encode_cmd("interface", "MotorControl", "Move",
        FCP_RESPONSE, { { "value", RESULT_SUCCESS } }, false);
    ASSERT_TRUE(msg.has_value());

    DecodedMsg decoded = fcp->decode_cmd(*msg);

    EXPECT_EQ(decoded.first, std::string("Move"));
    EXPECT_EQ(decoded.second["service_id"], (double)MOTOR_CONTROL_ID);
    EXPECT_EQ(decoded.second["method_id"], (double)MOVE_ID);
    EXPECT_EQ(decoded.second["value"], RESULT_SUCCESS);
    /* a response doesn't carry the request arguments */
    EXPECT_EQ(decoded.second.count("target"), 0u);
}

/*
 * Known issue in signal_parser.cpp: decode_signal() handles FCP_ENUM in the
 * same branch as FCP_SIGNED, so an enum whose top bit is set is sign-extended
 * (a 1 bit enum holding 1 decodes as -1, a 2 bit enum holding 2 as -2).
 * Disabled until the decoder treats enums as unsigned; remove the DISABLED_
 * prefix to check the fix.
 */
TEST_F(FcpTest, GivenEnumWithTopBitSet_WhenDecoding_ValueIsNotSignExtended)
{
    std::optional<CanData> response = fcp->encode_cmd("interface", "MotorControl", "Move",
        FCP_RESPONSE, { { "value", RESULT_FAILURE } }, false);
    std::optional<CanData> request = fcp->encode_cmd("interface", "MotorControl", "SetMode",
        FCP_REQUEST, { { "mode", MODE_BRAKE } }, false);
    ASSERT_TRUE(response.has_value());
    ASSERT_TRUE(request.has_value());

    EXPECT_EQ(fcp->decode_cmd(*response).second["value"], RESULT_FAILURE);
    EXPECT_EQ(fcp->decode_cmd(*request).second["mode"], MODE_BRAKE);
}

TEST_F(FcpTest, GivenMasterRequest_WhenDecodingCmd_IsRoutedToTheMasterRpc)
{
    std::optional<CanData> msg = fcp->encode_cmd("master", "MotorControl", "SetMode",
        FCP_REQUEST, { { "mode", MODE_RUN } }, false);
    ASSERT_TRUE(msg.has_value());

    DecodedMsg decoded = fcp->decode_cmd(*msg);

    EXPECT_EQ(decoded.first, std::string("SetMode"));
    EXPECT_EQ(decoded.second["mode"], MODE_RUN);
}

TEST_F(FcpTest, GivenUnknownRpcSid_WhenDecodingCmd_Throws)
{
    CanData msg(999, 2, (uint64_t)0);

    EXPECT_THROW(fcp->decode_cmd(msg), std::runtime_error);
}

TEST_F(FcpTest, GivenUnknownDeviceServiceOrMethod_WhenEncodingCmd_ReturnsNoMessage)
{
    EXPECT_FALSE(fcp->encode_cmd("unknown_dev", "MotorControl", "Move", FCP_REQUEST,
                        move_args_signals(), false)
            .has_value());
    EXPECT_FALSE(fcp->encode_cmd("interface", "UnknownService", "Move", FCP_REQUEST,
                        move_args_signals(), false)
            .has_value());
    EXPECT_FALSE(fcp->encode_cmd("interface", "MotorControl", "UnknownMethod", FCP_REQUEST,
                        move_args_signals(), false)
            .has_value());
}

TEST_F(FcpTest, GivenDeviceWithoutRpc_WhenEncodingCmd_ReturnsNoMessage)
{
    /* "silent" has a can protocol but no rpc block */
    EXPECT_FALSE(fcp->encode_cmd("silent", "MotorControl", "Move", FCP_REQUEST,
                        move_args_signals(), false)
            .has_value());
}

TEST_F(FcpTest, GivenProtocolWithoutRpc_WhenEncodingExtendedCmd_ReturnsNoMessage)
{
    /* "master" has rpc on can, but its can2b protocol has none; and "interface"
     * has no can2b protocol at all */
    EXPECT_FALSE(fcp->encode_cmd("master", "MotorControl", "Move", FCP_REQUEST,
                        move_args_signals(), true)
            .has_value());
    EXPECT_FALSE(fcp->encode_cmd("interface", "MotorControl", "Move", FCP_REQUEST,
                        move_args_signals(), true)
            .has_value());
}

/* ------------------------------------------------------------------------- */
/* FcpEnum: enums declared in the .fcp file (loaded through Fcp::decompile)  */
/* ------------------------------------------------------------------------- */

TEST_F(FcpTest, GivenValidFile_WhenDecompiling_DeclaredEnumsAreLoaded)
{
    ASSERT_EQ(fcp->enums.count("Result"), 1u);
    ASSERT_EQ(fcp->enums.count("Mode"), 1u);

    /* the key in Fcp::enums and the name the enum reports must agree */
    for (const auto& [key, fcp_enum] : fcp->enums) {
        ASSERT_NE(fcp_enum, nullptr);
        EXPECT_EQ(fcp_enum->name, key);
    }
}

TEST_F(FcpTest, GivenResultEnum_WhenLookingUp_ValuesFollowDeclarationOrder)
{
    FcpEnum* result = fcp->enums.at("Result");

    EXPECT_EQ(result->get_value("Success"), static_cast<int>(RESULT_SUCCESS));
    EXPECT_EQ(result->get_value("Failure"), static_cast<int>(RESULT_FAILURE));
    EXPECT_EQ(result->get_string(static_cast<int>(RESULT_SUCCESS)), "Success");
    EXPECT_EQ(result->get_string(static_cast<int>(RESULT_FAILURE)), "Failure");
}

TEST_F(FcpTest, GivenModeEnum_WhenLookingUp_ValuesFollowDeclarationOrder)
{
    FcpEnum* mode = fcp->enums.at("Mode");

    EXPECT_EQ(mode->get_value("Idle"), static_cast<int>(MODE_IDLE));
    EXPECT_EQ(mode->get_value("Run"), static_cast<int>(MODE_RUN));
    EXPECT_EQ(mode->get_value("Brake"), static_cast<int>(MODE_BRAKE));
    EXPECT_EQ(mode->get_string(static_cast<int>(MODE_IDLE)), "Idle");
    EXPECT_EQ(mode->get_string(static_cast<int>(MODE_RUN)), "Run");
    EXPECT_EQ(mode->get_string(static_cast<int>(MODE_BRAKE)), "Brake");
}

TEST_F(FcpTest, GivenDeclaredEnums_WhenAskingForUndeclaredEntries_ReturnsNothingOrThrows)
{
    FcpEnum* mode = fcp->enums.at("Mode");

    EXPECT_EQ(mode->get_string(3), "");
    EXPECT_EQ(mode->get_string(-1), "");
    /* "Success" is an enumerator of Result, enums must not leak into each other */
    EXPECT_THROW(mode->get_value("Success"), std::out_of_range);
    EXPECT_THROW(fcp->enums.at("Result")->get_value("Run"), std::out_of_range);
}

TEST_F(FcpTest, GivenEveryDeclaredEnumerator_WhenRoundTripping_NameAndValueAgree)
{
    const std::map<std::string, std::vector<std::string>> expected = {
        { "Result", { "Success", "Failure" } },
        { "Mode", { "Idle", "Run", "Brake" } },
    };

    for (const auto& [enum_name, enumerators] : expected) {
        FcpEnum* fcp_enum = fcp->enums.at(enum_name);
        for (const auto& enumerator : enumerators) {
            EXPECT_EQ(fcp_enum->get_string(fcp_enum->get_value(enumerator)), enumerator)
                << enum_name << "." << enumerator;
        }
    }
}

TEST_F(FcpTest, GivenEnumValueFromFcpEnum_WhenEncodedAndDecoded_NameIsRecovered)
{
    FcpEnum* mode = fcp->enums.at("Mode");

    /* Brake (2) is left out on purpose: it has the top bit of the 2 bit signal
     * set and is covered by the known sign extension issue test above. */
    for (const std::string name : { "Idle", "Run" }) {
        const int value = mode->get_value(name);

        std::optional<CanData> msg = fcp->encode_msg("interface", "MotorMode",
            { { "mode", static_cast<double>(value) } }, false);
        ASSERT_TRUE(msg.has_value());
        EXPECT_EQ(msg->get_data(0), value);

        DecodedMsg decoded = fcp->decode_msg(*msg);
        ASSERT_EQ(decoded.second.count("mode"), 1u);
        EXPECT_EQ(mode->get_string(static_cast<int>(decoded.second.at("mode"))), name);
    }
}

TEST_F(FcpTest, GivenNonExistentFile_WhenDecompiling_NoEnumIsLoaded)
{
    Fcp fcp;
    EXPECT_THROW(fcp.decompile("this_file_does_not_exist.fcp"), std::runtime_error);
    EXPECT_TRUE(fcp.enums.empty());
}

/* ------------------------------------------------------------------------- */
/* FcpEnum: unit tests on python objects built by hand                       */
/*                                                                           */
/* These don't need the .fcp file. They build objects shaped like the ones   */
/* the fcp parser hands to FcpEnum::decompile:                               */
/*   enum        -> .name, .enumeration (list)                               */
/*   enumerator  -> .name, .value (optional)                                 */
/* so cases the file doesn't contain (explicit values, None, empty enums...) */
/* can be exercised.                                                         */
/* ------------------------------------------------------------------------- */

namespace {

struct Enumerator {
    std::string name;
    std::optional<int> value; /* nullopt -> the python object has no `value` */
};

py::object simple_namespace()
{
    return py::module_::import("types").attr("SimpleNamespace");
}

py::object py_enum(const std::string& name, const std::vector<Enumerator>& enumerators)
{
    py::object ns = simple_namespace();

    py::list members;
    for (const auto& enumerator : enumerators) {
        py::object member = enumerator.value.has_value()
            ? ns(py::arg("name") = enumerator.name, py::arg("value") = *enumerator.value)
            : ns(py::arg("name") = enumerator.name);
        members.append(member);
    }

    return ns(py::arg("name") = name, py::arg("enumeration") = members);
}

FcpEnum make_enum(const std::string& name, const std::vector<Enumerator>& enumerators)
{
    FcpEnum fcp_enum;
    fcp_enum.decompile(py_enum(name, enumerators));
    return fcp_enum;
}

} // namespace

TEST(FcpEnumTest, GivenExplicitValues_WhenDecompiling_EachNameMapsToItsValue)
{
    FcpEnum level = make_enum("Level", { { "Low", 1 }, { "Mid", 5 }, { "High", 10 } });

    EXPECT_EQ(level.name, "Level");
    EXPECT_EQ(level.get_value("Low"), 1);
    EXPECT_EQ(level.get_value("Mid"), 5);
    EXPECT_EQ(level.get_value("High"), 10);
    EXPECT_EQ(level.get_string(1), "Low");
    EXPECT_EQ(level.get_string(5), "Mid");
    EXPECT_EQ(level.get_string(10), "High");
}

TEST(FcpEnumTest, GivenNoValues_WhenDecompiling_ValuesStartAtZeroAndCountUp)
{
    FcpEnum color = make_enum("Color",
        { { "Red", std::nullopt }, { "Green", std::nullopt }, { "Blue", std::nullopt } });

    EXPECT_EQ(color.get_value("Red"), 0);
    EXPECT_EQ(color.get_value("Green"), 1);
    EXPECT_EQ(color.get_value("Blue"), 2);
}

TEST(FcpEnumTest, GivenMixedValues_WhenDecompiling_MissingValueContinuesFromThePreviousOne)
{
    FcpEnum level = make_enum("Level",
        { { "Low", 1 }, { "Mid", 5 }, { "High", std::nullopt }, { "Max", std::nullopt } });

    EXPECT_EQ(level.get_value("Low"), 1);
    EXPECT_EQ(level.get_value("Mid"), 5);
    EXPECT_EQ(level.get_value("High"), 6);
    EXPECT_EQ(level.get_value("Max"), 7);
}

TEST(FcpEnumTest, GivenNoneValue_WhenDecompiling_IsTreatedAsMissing)
{
    py::object ns = simple_namespace();
    py::list members;
    members.append(ns(py::arg("name") = "First", py::arg("value") = 4));
    members.append(ns(py::arg("name") = "Second", py::arg("value") = py::none()));

    FcpEnum fcp_enum;
    fcp_enum.decompile(ns(py::arg("name") = "Opt", py::arg("enumeration") = members));

    EXPECT_EQ(fcp_enum.get_value("First"), 4);
    EXPECT_EQ(fcp_enum.get_value("Second"), 5);
}

TEST(FcpEnumTest, GivenNegativeValue_WhenDecompiling_ValueIsKeptAndCountingContinuesFromIt)
{
    FcpEnum status = make_enum("Status", { { "Error", -1 }, { "Ok", std::nullopt } });

    EXPECT_EQ(status.get_value("Error"), -1);
    EXPECT_EQ(status.get_value("Ok"), 0);
    EXPECT_EQ(status.get_string(-1), "Error");
}

TEST(FcpEnumTest, GivenEmptyEnumeration_WhenDecompiling_NameIsKeptAndLookupsFail)
{
    FcpEnum empty = make_enum("Empty", {});

    EXPECT_EQ(empty.name, "Empty");
    EXPECT_EQ(empty.get_string(0), "");
    EXPECT_THROW(empty.get_value("Anything"), std::out_of_range);
}

TEST(FcpEnumTest, GivenAlreadyDecompiledEnum_WhenDecompilingAgain_OldEnumeratorsAreDropped)
{
    FcpEnum fcp_enum = make_enum("First", { { "A", 0 }, { "B", 1 } });

    fcp_enum.decompile(py_enum("Second", { { "C", 7 } }));

    EXPECT_EQ(fcp_enum.name, "Second");
    EXPECT_EQ(fcp_enum.get_value("C"), 7);
    EXPECT_EQ(fcp_enum.get_string(7), "C");
    EXPECT_EQ(fcp_enum.get_string(0), "");
    EXPECT_EQ(fcp_enum.get_string(1), "");
    EXPECT_THROW(fcp_enum.get_value("A"), std::out_of_range);
    EXPECT_THROW(fcp_enum.get_value("B"), std::out_of_range);
}

/* Documents the current behaviour: names are unique keys, values are not. When
 * two names share a value both resolve to it, but the value only maps back to
 * the one declared last. */
TEST(FcpEnumTest, GivenDuplicateValues_WhenLookingUp_EveryNameResolvesAndLastNameWinsForTheValue)
{
    FcpEnum alias = make_enum("Alias", { { "Primary", 1 }, { "Secondary", 1 } });

    EXPECT_EQ(alias.get_value("Primary"), 1);
    EXPECT_EQ(alias.get_value("Secondary"), 1);
    EXPECT_EQ(alias.get_string(1), "Secondary");
}

TEST(FcpEnumTest, GivenUnknownValue_WhenGettingString_ReturnsEmptyString)
{
    FcpEnum fcp_enum = make_enum("Small", { { "A", 0 }, { "B", 1 } });

    EXPECT_EQ(fcp_enum.get_string(2), "");
    EXPECT_EQ(fcp_enum.get_string(-1), "");
    EXPECT_EQ(fcp_enum.get_string(1000000), "");
}

TEST(FcpEnumTest, GivenUnknownName_WhenGettingValue_ThrowsAndNamesTheEnumerator)
{
    FcpEnum fcp_enum = make_enum("Small", { { "A", 0 } });

    try {
        fcp_enum.get_value("Missing");
        FAIL() << "expected std::out_of_range";
    } catch (const std::out_of_range& ex) {
        EXPECT_NE(std::string(ex.what()).find("Missing"), std::string::npos)
            << "message was: " << ex.what();
    }
}

TEST(FcpEnumTest, GivenEnumerators_WhenGettingValueWithDifferentCase_ThrowsBecauseNamesAreCaseSensitive)
{
    FcpEnum fcp_enum = make_enum("Mode", { { "Run", 1 } });

    EXPECT_EQ(fcp_enum.get_value("Run"), 1);
    EXPECT_THROW(fcp_enum.get_value("run"), std::out_of_range);
    EXPECT_THROW(fcp_enum.get_value("RUN"), std::out_of_range);
}

TEST(FcpEnumTest, GivenEveryEnumerator_WhenRoundTripping_NameAndValueAgree)
{
    FcpEnum fcp_enum = make_enum("Gear",
        { { "Park", std::nullopt }, { "Reverse", 3 }, { "Neutral", std::nullopt }, { "Drive", 9 } });

    for (const char* name : { "Park", "Reverse", "Neutral", "Drive" })
        EXPECT_EQ(fcp_enum.get_string(fcp_enum.get_value(name)), name);
}

TEST(FcpEnumTest, GivenObjectWithoutName_WhenDecompiling_Throws)
{
    py::object ns = simple_namespace();
    FcpEnum fcp_enum;

    EXPECT_THROW(fcp_enum.decompile(ns(py::arg("enumeration") = py::list())),
        py::error_already_set);
}

TEST(FcpEnumTest, GivenObjectWithoutEnumeration_WhenDecompiling_Throws)
{
    py::object ns = simple_namespace();
    FcpEnum fcp_enum;

    EXPECT_THROW(fcp_enum.decompile(ns(py::arg("name") = "NoMembers")),
        py::error_already_set);
}

TEST(FcpEnumTest, GivenNonIntegerValue_WhenDecompiling_Throws)
{
    py::object ns = simple_namespace();
    py::list members;
    members.append(ns(py::arg("name") = "Bad", py::arg("value") = "not a number"));
    FcpEnum fcp_enum;

    EXPECT_THROW(fcp_enum.decompile(ns(py::arg("name") = "Broken", py::arg("enumeration") = members)),
        py::cast_error);
}

/*
 * Own the embedded python interpreter here instead of letting Fcp::decompile
 * create it lazily in a static object. That way the interpreter is finalized
 * before main() returns, not during static destruction (where it can crash at
 * exit). Fcp::decompile detects the running interpreter and reuses it.
 */
int main(int argc, char** argv)
{
    pybind11::scoped_interpreter interpreter;

    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}