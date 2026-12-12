#include <gtest/gtest.h>

#include "candata.h"
#include "fcp.hpp"
#include "fcp_device.hpp"
#include "fcp_message.hpp"

#include <cmath>
#include <optional>
#include <string>

using json = nlohmann::json;

/*
 * Test configuration constants.
 *
 * send_cmd signal layout:
 *   id:   bits  0-15
 *   dst:  bits 16-23
 *   arg1: bits 24-39
 *   arg2: bits 40-55
 *   arg3: bits 56-63
 */
static constexpr uint16_t INTERFACE_ID = 10;
static constexpr uint16_t MASTER_ID = 5;
static constexpr uint16_t CMD_ID = 3;
static constexpr uint16_t SEND_CMD_ID = 61;

/* Config-related constants */
static constexpr uint16_t CFG_ID = 7;
static constexpr uint32_t CFG_VALUE = 0x01020304;
static constexpr uint16_t REQ_GET_ID = 3;
static constexpr uint16_t REQ_SET_ID = 5;

/* Command arguments used by the tests */
static constexpr uint16_t CMD_ARG1 = 100;
static constexpr uint16_t CMD_ARG2 = 200;
static constexpr uint16_t CMD_ARG3 = 50;

static json make_signal(std::string name, int start, int length)
{
    return json { { "name", name },
        { "start", start },
        { "length", length },
        { "scale", 1 },
        { "offset", 0 },
        { "type", "unsigned" },
        { "byte_order", "little_endian" },
        { "mux", "" },
        { "mux_count", 1 },
        { "unit", "" },
        { "comment", "" },
        { "min_value", 0 },
        { "max_value", 65535 } };
}

static json make_send_cmd_msg_json(uint16_t msg_id)
{
    return json { { "name", "send_cmd" },
        { "id", msg_id },
        { "dlc", 8 },
        { "frequency", 0 },
        { "extended_frame", false },
        { "signals", json { { "id", make_signal("id", 0, 16) }, { "dst", make_signal("dst", 16, 8) }, { "arg1", make_signal("arg1", 24, 16) }, { "arg2", make_signal("arg2", 40, 16) }, { "arg3", make_signal("arg3", 56, 8) } } } };
}

static json make_device_json(std::string name, uint16_t id)
{
    return json { { "name", name },
        { "id", id },
        { "comment", "test device" },
        { "msgs", json::object() },
        { "cmds", json::object() },
        { "cfgs", json::object() } };
}

static json make_cfg_json(std::string name, uint16_t id)
{
    return json { { "name", name }, { "id", id }, { "comment", "test cfg" } };
}

/*
 * Builds req_get/req_set common messages with the layout:
 *   id:   bits  0-15
 *   dst:  bits 16-23
 *   data: bits 24-55 (req_set only)
 */
static json make_req_msg_json(std::string name, uint16_t msg_id)
{
    json signals = { { "id", make_signal("id", 0, 16) },
        { "dst", make_signal("dst", 16, 8) } };

    if (name == "req_set") {
        signals["data"] = make_signal("data", 24, 32);
    }

    return json { { "name", name },
        { "id", msg_id },
        { "dlc", 8 },
        { "frequency", 0 },
        { "extended_frame", false },
        { "signals", signals } };
}

/*
 * Builds a valid FCP config. `send_cmd_id` is the message id given to the
 * common "send_cmd" message; 0 turns the message off entirely.
 */
static json make_config(uint16_t send_cmd_id)
{
    json devices;
    devices["interface"] = make_device_json("interface", INTERFACE_ID);

    json master = make_device_json("master", MASTER_ID);
    master["cmds"]["cmd_1"] = json { { "name", "cmd_1" }, { "id", CMD_ID },
        { "n_args", 3 }, { "comment", "test command" },
        { "args", json::array() }, { "rets", json::array() } };
    devices["master"] = master;

    json common = json { { "name", "common" }, { "id", 0 },
        { "comment", "common device" }, { "msgs", json::object() },
        { "cmds", json::object() }, { "cfgs", json::object() } };
    if (send_cmd_id > 0) {
        common["msgs"]["send_cmd"] = make_send_cmd_msg_json(send_cmd_id);
    }

    return json {
        { "devices", devices }, { "common", common }, { "logs", json::object() }
    };
}

static json get_send_cmd_signal_map(double id, double dst, double arg1,
    double arg2, double arg3)
{
    return {
        { "id", id }, { "dst", dst }, { "arg1", arg1 }, { "arg2", arg2 }, { "arg3", arg3 }
    };
}

/*
 * Builds an FCP config with config support: the "interface" device owns
 * `cfg_1`, and the common device carries `req_get`/`req_set` (unless their
 * ids are 0, which turns the message off entirely).
 */
static json make_config_with_cfgs(uint16_t send_cmd_id, uint16_t req_get_id,
    uint16_t req_set_id)
{
    json config = make_config(send_cmd_id);

    json interface = config["devices"]["interface"];
    interface["cfgs"]["cfg_1"] = make_cfg_json("cfg_1", CFG_ID);
    config["devices"]["interface"] = interface;

    if (req_get_id > 0) {
        config["common"]["msgs"]["req_get"] = make_req_msg_json("req_get", req_get_id);
    }
    if (req_set_id > 0) {
        config["common"]["msgs"]["req_set"] = make_req_msg_json("req_set", req_set_id);
    }

    return config;
}

TEST(FcpEncodeCmd, GivenValidConfig_WhenEncodingCmd_MessageIdIsSendCmdId)
{
    Fcp fcp;
    fcp.decompile(make_config(SEND_CMD_ID));

    std::optional<CanData> msg = fcp.encode_cmd("interface", "cmd_1", "master",
        CMD_ARG1, CMD_ARG2, CMD_ARG3);

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_sid(), (SEND_CMD_ID << 5) | INTERFACE_ID);
    EXPECT_EQ(get_msg_id(msg->get_sid()), (uint32_t)SEND_CMD_ID);
    EXPECT_EQ(get_dev_id(msg->get_sid()), (uint32_t)INTERFACE_ID);
    EXPECT_EQ(msg->get_dlc(), 8);
}

TEST(FcpEncodeCmd, GivenValidConfig_WhenEncodingCmd_PayloadCarriesCmdIdAndDstId)
{
    Fcp fcp;
    fcp.decompile(make_config(SEND_CMD_ID));

    std::optional<CanData> msg = fcp.encode_cmd("interface", "cmd_1", "master",
        CMD_ARG1, CMD_ARG2, CMD_ARG3);

    ASSERT_TRUE(msg.has_value());
    /* Signal layout:
     * id: bits 0-15 | dst: bits 16-23 | arg1: bits 24-39
     * arg2: bits 40-55 | arg3: bits 56-63                             */
    EXPECT_EQ(msg->get_data(0), (uint16_t)CMD_ID);
    EXPECT_EQ(msg->get_data(1), (uint16_t)(MASTER_ID | (CMD_ARG1 << 8)));
    EXPECT_EQ(msg->get_data(2),
        (uint16_t)((CMD_ARG1 >> 8) | ((CMD_ARG2 & 0xFF) << 8)));
    EXPECT_EQ(msg->get_data(3), (uint16_t)((CMD_ARG2 >> 8) | (CMD_ARG3 << 8)));
}

TEST(FcpEncodeCmd, GivenEncodedCmdFrame_WhenDecodingViaSendCmd_DecodesAllSignals)
{
    Fcp fcp;
    json config = make_config(SEND_CMD_ID);
    fcp.decompile(config);

    std::optional<CanData> msg = fcp.encode_cmd("interface", "cmd_1", "master",
        CMD_ARG1, CMD_ARG2, CMD_ARG3);
    ASSERT_TRUE(msg.has_value());

    FcpMessage send_cmd;
    send_cmd.decompile(config["common"]["msgs"]["send_cmd"]);

    DecodedMsg decoded = send_cmd.decode_msg(*msg);
    EXPECT_EQ(decoded.first, std::string("send_cmd"));
    ASSERT_EQ(decoded.second.count("id"), 1u);
    ASSERT_EQ(decoded.second.count("dst"), 1u);
    ASSERT_EQ(decoded.second.count("arg1"), 1u);
    ASSERT_EQ(decoded.second.count("arg2"), 1u);
    ASSERT_EQ(decoded.second.count("arg3"), 1u);
    EXPECT_EQ(decoded.second["id"], (double)CMD_ID);
    EXPECT_EQ(decoded.second["dst"], (double)MASTER_ID);
    EXPECT_EQ(decoded.second["arg1"], (double)CMD_ARG1);
    EXPECT_EQ(decoded.second["arg2"], (double)CMD_ARG2);
    EXPECT_EQ(decoded.second["arg3"], (double)CMD_ARG3);
}

TEST(FcpEncodeCmd, GivenUnknownDeviceOrCommand_WhenEncodingCmd_ReturnsNoMessage)
{
    Fcp fcp;
    fcp.decompile(make_config(SEND_CMD_ID));

    EXPECT_FALSE(fcp.encode_cmd("unknown_dev", "cmd_1", "master", CMD_ARG1,
                        CMD_ARG2, CMD_ARG3)
            .has_value());
    EXPECT_FALSE(fcp.encode_cmd("interface", "cmd_1", "unknown_dev", CMD_ARG1,
                        CMD_ARG2, CMD_ARG3)
            .has_value());
    EXPECT_FALSE(fcp.encode_cmd("interface", "unknown_cmd", "master", CMD_ARG1,
                        CMD_ARG2, CMD_ARG3)
            .has_value());
}

TEST(FcpEncodeCmd, GivenNoSendCmdInCommon_WhenEncodingCmd_ReturnsNoMessage)
{
    Fcp fcp;
    fcp.decompile(make_config(0));

    EXPECT_FALSE(fcp.encode_cmd("interface", "cmd_1", "master", CMD_ARG1,
                        CMD_ARG2, CMD_ARG3)
            .has_value());
}

TEST(FcpMessageEncodeCmd, GivenSignalMap_WhenEncodingCmd_UsesProvidedMsgId)
{
    json config = make_config(SEND_CMD_ID);

    FcpMessage send_cmd;
    send_cmd.decompile(config["common"]["msgs"]["send_cmd"]);

    const uint8_t dev_id = 7;
    const uint32_t msg_id = 63;
    CanData msg = send_cmd.encode_cmd(
        get_send_cmd_signal_map(CMD_ID, MASTER_ID, CMD_ARG1, CMD_ARG2, CMD_ARG3),
        dev_id, msg_id);

    EXPECT_EQ(get_msg_id(msg.get_sid()), msg_id);
    EXPECT_EQ(get_dev_id(msg.get_sid()), (uint32_t)dev_id);

    DecodedMsg decoded = send_cmd.decode_msg(msg);
    EXPECT_EQ(decoded.first, std::string("send_cmd"));
    EXPECT_EQ(decoded.second["id"], (double)CMD_ID);
    EXPECT_EQ(decoded.second["dst"], (double)MASTER_ID);
    EXPECT_EQ(decoded.second["arg1"], (double)CMD_ARG1);
    EXPECT_EQ(decoded.second["arg2"], (double)CMD_ARG2);
    EXPECT_EQ(decoded.second["arg3"], (double)CMD_ARG3);
}

TEST(FcpEncodeCfgGet, GivenValidConfig_WhenEncodingCfgGet_MessageIdIsReqGetId)
{
    Fcp fcp;
    fcp.decompile(make_config_with_cfgs(SEND_CMD_ID, REQ_GET_ID, REQ_SET_ID));

    std::optional<CanData> msg = fcp.encode_cfg_get("master", "cfg_1", "interface");

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_sid(), (REQ_GET_ID << 5) | MASTER_ID);
    EXPECT_EQ(get_msg_id(msg->get_sid()), (uint32_t)REQ_GET_ID);
    EXPECT_EQ(get_dev_id(msg->get_sid()), (uint32_t)MASTER_ID);
    EXPECT_EQ(msg->get_dlc(), 8);
}

TEST(FcpEncodeCfgGet, GivenValidConfig_WhenEncodingCfgGet_PayloadCarriesCfgIdAndDstId)
{
    Fcp fcp;
    fcp.decompile(make_config_with_cfgs(SEND_CMD_ID, REQ_GET_ID, REQ_SET_ID));

    std::optional<CanData> msg = fcp.encode_cfg_get("master", "cfg_1", "interface");

    ASSERT_TRUE(msg.has_value());
    /* Signal layout: id: bits 0-15 | dst: bits 16-23 */
    EXPECT_EQ(msg->get_data(0), (uint16_t)CFG_ID);
    EXPECT_EQ(msg->get_data(1), (uint16_t)INTERFACE_ID);
    EXPECT_EQ(msg->get_data(2), (uint16_t)0);
    EXPECT_EQ(msg->get_data(3), (uint16_t)0);
}

TEST(FcpEncodeCfgGet, GivenEncodedCfgGetFrame_WhenDecodingViaReqGet_DecodesAllSignals)
{
    json config = make_config_with_cfgs(SEND_CMD_ID, REQ_GET_ID, REQ_SET_ID);
    Fcp fcp;
    fcp.decompile(config);

    std::optional<CanData> msg = fcp.encode_cfg_get("master", "cfg_1", "interface");
    ASSERT_TRUE(msg.has_value());

    FcpMessage req_get;
    req_get.decompile(config["common"]["msgs"]["req_get"]);

    DecodedMsg decoded = req_get.decode_msg(*msg);
    EXPECT_EQ(decoded.first, std::string("req_get"));
    ASSERT_EQ(decoded.second.count("id"), 1u);
    ASSERT_EQ(decoded.second.count("dst"), 1u);
    EXPECT_EQ(decoded.second["id"], (double)CFG_ID);
    EXPECT_EQ(decoded.second["dst"], (double)INTERFACE_ID);
}

TEST(FcpEncodeCfgGet, GivenUnknownDeviceOrCfg_WhenEncodingCfgGet_ReturnsNoMessage)
{
    Fcp fcp;
    fcp.decompile(make_config_with_cfgs(SEND_CMD_ID, REQ_GET_ID, REQ_SET_ID));

    EXPECT_FALSE(fcp.encode_cfg_get("unknown_dev", "cfg_1", "interface").has_value());
    EXPECT_FALSE(fcp.encode_cfg_get("master", "cfg_1", "unknown_dev").has_value());
    EXPECT_FALSE(fcp.encode_cfg_get("master", "unknown_cfg", "interface").has_value());
}

TEST(FcpEncodeCfgGet, GivenNoReqGetInCommon_WhenEncodingCfgGet_ReturnsNoMessage)
{
    Fcp fcp;
    fcp.decompile(make_config_with_cfgs(SEND_CMD_ID, 0, REQ_SET_ID));

    EXPECT_FALSE(fcp.encode_cfg_get("master", "cfg_1", "interface").has_value());
}

TEST(FcpEncodeCfgSet, GivenValidConfig_WhenEncodingCfgSet_MessageIdIsReqSetId)
{
    Fcp fcp;
    fcp.decompile(make_config_with_cfgs(SEND_CMD_ID, REQ_GET_ID, REQ_SET_ID));

    std::optional<CanData> msg = fcp.encode_cfg_set("master", "cfg_1", "interface",
        CFG_VALUE);

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_sid(), (REQ_SET_ID << 5) | MASTER_ID);
    EXPECT_EQ(get_msg_id(msg->get_sid()), (uint32_t)REQ_SET_ID);
    EXPECT_EQ(get_dev_id(msg->get_sid()), (uint32_t)MASTER_ID);
    EXPECT_EQ(msg->get_dlc(), 8);
}

TEST(FcpEncodeCfgSet, GivenValidConfig_WhenEncodingCfgSet_PayloadCarriesValue)
{
    Fcp fcp;
    fcp.decompile(make_config_with_cfgs(SEND_CMD_ID, REQ_GET_ID, REQ_SET_ID));

    std::optional<CanData> msg = fcp.encode_cfg_set("master", "cfg_1", "interface",
        CFG_VALUE);

    ASSERT_TRUE(msg.has_value());
    /* Signal layout:
     * id: bits 0-15 | dst: bits 16-23 | data: bits 24-55      */
    EXPECT_EQ(msg->get_data(0), (uint16_t)CFG_ID);
    EXPECT_EQ(msg->get_data(1), (uint16_t)(INTERFACE_ID | ((CFG_VALUE & 0xFF) << 8)));
    EXPECT_EQ(msg->get_data(2), (uint16_t)((CFG_VALUE >> 8) & 0xFFFF));
    EXPECT_EQ(msg->get_data(3), (uint16_t)((CFG_VALUE >> 24) & 0xFF));
}

TEST(FcpEncodeCfgSet, GivenEncodedCfgSetFrame_WhenDecodingViaReqSet_DecodesAllSignals)
{
    json config = make_config_with_cfgs(SEND_CMD_ID, REQ_GET_ID, REQ_SET_ID);
    Fcp fcp;
    fcp.decompile(config);

    std::optional<CanData> msg = fcp.encode_cfg_set("master", "cfg_1", "interface",
        CFG_VALUE);
    ASSERT_TRUE(msg.has_value());

    FcpMessage req_set;
    req_set.decompile(config["common"]["msgs"]["req_set"]);

    DecodedMsg decoded = req_set.decode_msg(*msg);
    EXPECT_EQ(decoded.first, std::string("req_set"));
    ASSERT_EQ(decoded.second.count("id"), 1u);
    ASSERT_EQ(decoded.second.count("dst"), 1u);
    ASSERT_EQ(decoded.second.count("data"), 1u);
    EXPECT_EQ(decoded.second["id"], (double)CFG_ID);
    EXPECT_EQ(decoded.second["dst"], (double)INTERFACE_ID);
    EXPECT_EQ(decoded.second["data"], (double)CFG_VALUE);
}

TEST(FcpEncodeCfgSet, GivenUnknownDeviceOrCfg_WhenEncodingCfgSet_ReturnsNoMessage)
{
    Fcp fcp;
    fcp.decompile(make_config_with_cfgs(SEND_CMD_ID, REQ_GET_ID, REQ_SET_ID));

    EXPECT_FALSE(fcp.encode_cfg_set("unknown_dev", "cfg_1", "interface", CFG_VALUE)
            .has_value());
    EXPECT_FALSE(fcp.encode_cfg_set("master", "cfg_1", "unknown_dev", CFG_VALUE)
            .has_value());
    EXPECT_FALSE(fcp.encode_cfg_set("master", "unknown_cfg", "interface", CFG_VALUE)
            .has_value());
}

TEST(FcpEncodeCfgSet, GivenNoReqSetInCommon_WhenEncodingCfgSet_ReturnsNoMessage)
{
    Fcp fcp;
    fcp.decompile(make_config_with_cfgs(SEND_CMD_ID, REQ_GET_ID, 0));

    EXPECT_FALSE(fcp.encode_cfg_set("master", "cfg_1", "interface", CFG_VALUE)
            .has_value());
}

/*
 * Message encoding constants.
 *
 * torques: four signed 16 bit signals, scale 0.001 (Nm), one per wheel:
 *   fl: bits  0-15 | fr: bits 16-31 | rl: bits 32-47 | rr: bits 48-63
 * pedals: two unsigned 16 bit signals, scale 0.01 (%):
 *   throttle: bits 0-15 | brake: bits 16-31
 * counter: one unsigned 64 bit signal, scale 1:
 *   count: bits 0-63
 */
static constexpr uint16_t CAR_ID = 13;
static constexpr uint16_t TORQUES_ID = 4;
static constexpr uint16_t PEDALS_ID = 3;
static constexpr uint16_t COUNTER_ID = 5;

static json make_scaled_signal(std::string name, int start, int length,
    double scale, std::string type)
{
    json signal = make_signal(name, start, length);
    signal["scale"] = scale;
    signal["type"] = type;
    return signal;
}

/* Builds a valid FCP config whose "car" device sends the torques, pedals and counter messages. */
static json make_config_with_msgs()
{
    json config = make_config(SEND_CMD_ID);

    json car = make_device_json("car", CAR_ID);
    car["msgs"]["torques"] = json { { "name", "torques" },
        { "id", TORQUES_ID },
        { "dlc", 8 },
        { "frequency", 0 },
        { "signals", json { { "torque_fl", make_scaled_signal("torque_fl", 0, 16, 0.001, "signed") }, { "torque_fr", make_scaled_signal("torque_fr", 16, 16, 0.001, "signed") }, { "torque_rl", make_scaled_signal("torque_rl", 32, 16, 0.001, "signed") }, { "torque_rr", make_scaled_signal("torque_rr", 48, 16, 0.001, "signed") } } } };
    car["msgs"]["pedals"] = json { { "name", "pedals" },
        { "id", PEDALS_ID },
        { "dlc", 4 },
        { "frequency", 0 },
        { "signals", json { { "throttle", make_scaled_signal("throttle", 0, 16, 0.01, "unsigned") }, { "brake", make_scaled_signal("brake", 16, 16, 0.01, "unsigned") } } } };
    car["msgs"]["counter"] = json { { "name", "counter" },
        { "id", COUNTER_ID },
        { "dlc", 8 },
        { "frequency", 0 },
        { "signals", json { { "count", make_scaled_signal("count", 0, 64, 1.0, "unsigned") } } } };
    config["devices"]["car"] = car;

    return config;
}

TEST(FcpEncodeMsg, GivenFractionalSignedSignals_WhenEncodingMsg_PayloadCarriesScaledValues)
{
    Fcp fcp;
    fcp.decompile(make_config_with_msgs());

    std::optional<CanData> msg = fcp.encode_msg("car", "torques",
        { { "torque_fl", 1.5 }, { "torque_fr", 2.345 }, { "torque_rl", 10.0 }, { "torque_rr", 0.25 } });

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_data(0), (uint16_t)1500);
    EXPECT_EQ(msg->get_data(1), (uint16_t)2345);
    EXPECT_EQ(msg->get_data(2), (uint16_t)10000);
    EXPECT_EQ(msg->get_data(3), (uint16_t)250);
}

TEST(FcpEncodeMsg, GivenNegativeSignedSignal_WhenEncodingMsg_SignalsAboveItAreUnchanged)
{
    Fcp fcp;
    fcp.decompile(make_config_with_msgs());

    std::optional<CanData> msg = fcp.encode_msg("car", "torques",
        { { "torque_fl", -1.5 }, { "torque_fr", 2.345 }, { "torque_rl", -10.0 }, { "torque_rr", 0.25 } });

    ASSERT_TRUE(msg.has_value());
    /* Two's complement in each signal's own 16 bits only */
    EXPECT_EQ(msg->get_data(0), (uint16_t)-1500);
    EXPECT_EQ(msg->get_data(1), (uint16_t)2345);
    EXPECT_EQ(msg->get_data(2), (uint16_t)-10000);
    EXPECT_EQ(msg->get_data(3), (uint16_t)250);
}

TEST(FcpEncodeMsg, GivenNegativeFractionalSignedSignals_WhenDecodingEncodedMsg_ValuesRoundTrip)
{
    Fcp fcp;
    fcp.decompile(make_config_with_msgs());

    std::optional<CanData> msg = fcp.encode_msg("car", "torques",
        { { "torque_fl", -1.5 }, { "torque_fr", -0.001 }, { "torque_rl", -32.768 }, { "torque_rr", 32.767 } });
    ASSERT_TRUE(msg.has_value());

    DecodedMsg decoded = fcp.decode_msg(*msg);
    EXPECT_EQ(decoded.first, std::string("torques"));
    EXPECT_NEAR(decoded.second["torque_fl"], -1.5, 1e-9);
    EXPECT_NEAR(decoded.second["torque_fr"], -0.001, 1e-9);
    EXPECT_NEAR(decoded.second["torque_rl"], -32.768, 1e-9);
    EXPECT_NEAR(decoded.second["torque_rr"], 32.767, 1e-9);
}

TEST(FcpEncodeMsg, GivenValueBetweenSteps_WhenEncodingMsg_RoundsToTheNearestStep)
{
    Fcp fcp;
    fcp.decompile(make_config_with_msgs());

    std::optional<CanData> msg = fcp.encode_msg("car", "torques",
        { { "torque_fl", 2.0006 }, { "torque_fr", 2.0004 }, { "torque_rl", -2.0006 }, { "torque_rr", -2.0004 } });

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_data(0), (uint16_t)2001);
    EXPECT_EQ(msg->get_data(1), (uint16_t)2000);
    EXPECT_EQ(msg->get_data(2), (uint16_t)-2001);
    EXPECT_EQ(msg->get_data(3), (uint16_t)-2000);
}

TEST(FcpEncodeMsg, GivenFractionalUnsignedSignals_WhenDecodingEncodedMsg_ValuesRoundTrip)
{
    Fcp fcp;
    fcp.decompile(make_config_with_msgs());

    std::optional<CanData> msg = fcp.encode_msg("car", "pedals",
        { { "throttle", 45.67 }, { "brake", 0.5 } });
    ASSERT_TRUE(msg.has_value());

    EXPECT_EQ(msg->get_data(0), (uint16_t)4567);
    EXPECT_EQ(msg->get_data(1), (uint16_t)50);

    DecodedMsg decoded = fcp.decode_msg(*msg);
    EXPECT_EQ(decoded.first, std::string("pedals"));
    EXPECT_NEAR(decoded.second["throttle"], 45.67, 1e-9);
    EXPECT_NEAR(decoded.second["brake"], 0.5, 1e-9);
}

TEST(FcpEncodeMsg, GivenNegativeUnsignedSignal_WhenEncodingMsg_EncodesZero)
{
    Fcp fcp;
    fcp.decompile(make_config_with_msgs());

    std::optional<CanData> msg = fcp.encode_msg("car", "pedals",
        { { "throttle", -20.0 }, { "brake", 30.0 } });

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_data(0), (uint16_t)0);
    EXPECT_EQ(msg->get_data(1), (uint16_t)3000);
}

TEST(FcpEncodeMsg, GivenUnsignedSignalAboveItsRange_WhenEncodingMsg_SaturatesToItsMaximum)
{
    Fcp fcp;
    fcp.decompile(make_config_with_msgs());

    std::optional<CanData> msg = fcp.encode_msg("car", "pedals",
        { { "throttle", 700.0 }, { "brake", 30.0 } });

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_data(0), (uint16_t)65535);
    EXPECT_EQ(msg->get_data(1), (uint16_t)3000);
}

TEST(FcpEncodeMsg, GivenSignedSignalsBeyondTheirRange_WhenEncodingMsg_SaturatesWithTheirSign)
{
    Fcp fcp;
    fcp.decompile(make_config_with_msgs());

    std::optional<CanData> msg = fcp.encode_msg("car", "torques",
        { { "torque_fl", 32.768 }, { "torque_fr", 2.345 }, { "torque_rl", -40.0 }, { "torque_rr", 0.25 } });

    ASSERT_TRUE(msg.has_value());
    EXPECT_EQ(msg->get_data(0), (uint16_t)32767);
    EXPECT_EQ(msg->get_data(1), (uint16_t)2345);
    EXPECT_EQ(msg->get_data(2), (uint16_t)-32768);
    EXPECT_EQ(msg->get_data(3), (uint16_t)250);
}

TEST(FcpEncodeMsg, GivenNaNSignals_WhenEncodingMsg_EncodesZero)
{
    Fcp fcp;
    fcp.decompile(make_config_with_msgs());

    std::optional<CanData> torques = fcp.encode_msg("car", "torques",
        { { "torque_fl", NAN }, { "torque_fr", 2.345 }, { "torque_rl", 10.0 }, { "torque_rr", 0.25 } });
    std::optional<CanData> pedals = fcp.encode_msg("car", "pedals",
        { { "throttle", NAN }, { "brake", 30.0 } });

    ASSERT_TRUE(torques.has_value());
    EXPECT_EQ(torques->get_data(0), (uint16_t)0);
    EXPECT_EQ(torques->get_data(1), (uint16_t)2345);
    ASSERT_TRUE(pedals.has_value());
    EXPECT_EQ(pedals->get_data(0), (uint16_t)0);
    EXPECT_EQ(pedals->get_data(1), (uint16_t)3000);
}

TEST(FcpEncodeMsg, GivenUnsigned64BitValueAbove2To63_WhenDecodingEncodedMsg_ValueRoundTrips)
{
    Fcp fcp;
    fcp.decompile(make_config_with_msgs());

    /* Exact as a double, and beyond the range of int64_t */
    double count = std::ldexp(1.0, 63) + 4096;
    std::optional<CanData> msg = fcp.encode_msg("car", "counter", { { "count", count } });
    ASSERT_TRUE(msg.has_value());

    EXPECT_EQ(msg->get_data(0), (uint16_t)0x1000);
    EXPECT_EQ(msg->get_data(1), (uint16_t)0);
    EXPECT_EQ(msg->get_data(2), (uint16_t)0);
    EXPECT_EQ(msg->get_data(3), (uint16_t)0x8000);

    DecodedMsg decoded = fcp.decode_msg(*msg);
    EXPECT_EQ(decoded.first, std::string("counter"));
    EXPECT_EQ(decoded.second["count"], count);
}

TEST(FcpEncodeMsg, GivenUnsigned64BitValueOf2To64_WhenEncodingMsg_SaturatesToItsMaximum)
{
    Fcp fcp;
    fcp.decompile(make_config_with_msgs());

    std::optional<CanData> msg = fcp.encode_msg("car", "counter", { { "count", std::ldexp(1.0, 64) } });

    ASSERT_TRUE(msg.has_value());
    for (uint8_t i = 0; i < 4; i++) {
        EXPECT_EQ(msg->get_data(i), (uint16_t)0xFFFF);
    }
}

TEST(FcpEncodeMsg, GivenUnknownDeviceOrMsg_WhenEncodingMsg_ReturnsNoMessage)
{
    Fcp fcp;
    fcp.decompile(make_config_with_msgs());

    EXPECT_FALSE(fcp.encode_msg("unknown_dev", "torques", {}).has_value());
    EXPECT_FALSE(fcp.encode_msg("car", "unknown_msg", {}).has_value());
}
