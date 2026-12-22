#ifndef VALLOX_H
#define VALLOX_H

#include <Arduino.h>
#include <HardwareSerial.h>
#include <functional>

#include "vallox_protocol.h"

#define VX_MSG_LENGTH 6
#define VX_MSG_DOMAIN 0x01
#define VX_MSG_POLL_BYTE 0x00
#define NOT_SET -999
#define QUERY_INTERVAL 300000 // in ms (5min)
#define RETRY_INTERVAL 5000 // in ms (5 sec)
#define LIVE_QUERY_INTERVAL 60000 // in ms (1 min)
#define REQUEST_GAP 100 // minimum time between poll frames, in ms
#define REQUEST_QUEUE_LENGTH 24
#define EXTRA_REGISTER_COUNT 11 // must match extraRegisters[] in Vallox.cpp
#define REQUEST_TIMEOUT 2000 // ms to wait for a poll reply before freeing the slot
#define STATUS_LOCK_TIMEOUT 5000 // allows one in-flight poll plus the status poll
#define WRITE_REPLY_WAIT_MS 300 // treat an outstanding poll as blocking writes for this long
#define WRITE_HOLD_MS 2500 // max wait for bus idle before failing a queued write
#define WRITE_QUEUE_LENGTH 6
#define SWITCH_CONFIRM_TIMEOUT 5000 // ms to wait for a flags06 read before or after activation
#define SWITCH_CHECK_INTERVAL 1000 // ms between flags06 reads while waiting
#define EXTRA_MAX_MISSES 3 // consecutive unanswered polls before backing off
#define EXTRA_BACKOFF_INTERVAL 3600000UL // probe unanswered registers hourly

// Cache fields updated only after a write is actually transmitted
enum WriteKind : byte {
  WK_NONE = 0,
  WK_FAN_SPEED,
  WK_DEFAULT_FAN_SPEED,
  WK_HEATING_TARGET,
  WK_SERVICE_PERIOD,
  WK_SERVICE_COUNTER,
  WK_STATUS,
  WK_SWITCH_ON,
  WK_EXTRA // writable extra register; decoded value goes to extraValues
};

// How an extra register's raw byte is decoded
enum ExtraDecode : byte {
  DEC_RAW = 0,     // raw byte as decimal (writable)
  DEC_NTC,         // NTC table, °C (writable)
  DEC_FAN_SPEED,   // fan bitmask, 1-8
  DEC_BIT_FREEZE   // cell freeze alarm bit only
};

// How often an extra register is polled
enum ExtraPoll : byte {
  POLL_LIVE = 0,   // after init and every LIVE_QUERY_INTERVAL
  POLL_SETTING     // after init and every QUERY_INTERVAL
};

struct ExtraRegister {
  byte variable;
  ExtraDecode decode;
  ExtraPoll poll;
  bool writable;
  int16_t min; // write range, inclusive (writable registers only)
  int16_t max;
};

struct PendingWrite {
  bool active;
  byte variable;
  byte value;
  byte target;
  byte kind;
  int decoded;
  unsigned long queuedAt; // original enqueue time; kept on coalesce
};

// senders and receivers
#define VX_MSG_MAINBOARD_1 0x11
#define VX_MSG_MAINBOARDS 0x10
#define VX_MSG_PANEL_1 0x21 // This panel address, should not be same with other panel(s)
#define VX_MSG_THIS_PANEL 0x22 // This panel address, should not be same with other panel(s)
#define VX_MSG_PANELS 0x20

#define CO2_LIFE_TIME_MS 2000 // Maximum time that LO and HI bytes are considered to be the same value

#define DEBUG_PRINT_CALLBACK_SIGNATURE std::function<void(String debugPrint)> debugPrintCallback
#define PACKET_CALLBACK_SIGNATURE std::function<void(byte* packet, unsigned int length, char* packetDirection)> packetCallback
#define STATUS_CHANGED_CALLBACK_SIGNATURE std::function<void()> statusChangedCallback
#define TEMPERATURE_CHANGED_CALLBACK_SIGNATURE std::function<void()> temperatureChangedCallback

struct intValue {
  int value;
  unsigned long lastReceived;
};

struct booleanValue {
  boolean value;
  unsigned long lastReceived;
};

struct byteValue {
  byte value;
  unsigned long lastReceived;
};
    
class Vallox {
  public:
    // constructors
    Vallox();
    Vallox(boolean isDebug);

    bool connect(HardwareSerial *s);
    
    // initializes data by polling
    // call only once and use loop() afterwards to keep up-to-date
    void init();
    
    // listen bus for data
    void loop();

    // Request all configurations
    void requestConfig();

    // get data from cache
    unsigned long getUpdated(); // time when data was last updated
    
    int getInsideTemp();
    int getOutsideTemp();
    int getIncomingTemp();
    int getExhaustTemp();

    boolean isOn();
    boolean isRhMode();
    boolean isHeatingMode();
    boolean isSummerMode();
    boolean isErrorRelay();
    boolean isMotorIn();
    boolean isFrontHeating();
    boolean isMotorOut();
    boolean isExtraFunc();
    boolean isFilter();
    boolean isHeating();
    boolean isFault();
    boolean isServiceNeeded();
    boolean isSwitchActive();
    
    int getFanSpeed();
    int getDefaultFanSpeed();
    int getRh1();
    int getRh2();
    int getCO2();
    int getServicePeriod();
    int getServiceCounter();
    int getHeatingTarget();
    // Extra registers; NOT_SET until decoded (also supports A3 b4 / 08 b2).
    int getExtraValue(byte variable);
    int getReadOnlyValue(byte variable) { return getExtraValue(variable); }

    // get data from cache (settings)
    int getSwitchType(); // (0 = fireplace, 1 = boost, NOT_SET = null)

    // set data in Vallox bus
    void setFanSpeed(int speed);
    void setDefaultFanSpeed(int speed);
    void setOn();
    void setOff();
    void setRhModeOn();
    void setRhModeOff();
    void setHeatingModeOn();
    void setHeatingModeOff();
    void setServicePeriod(int months);
    void setServiceCounter(int months);
    void setHeatingTarget(int temp);

    void setSwitchOn(); // Sets boost/fireplace on

    // Writes a writable extra register (e.g. motor percentages). Rejects
    // read-only, out-of-range and unsupported (backed-off) registers.
    bool setExtraValue(byte variable, int value);
    
    void setDebug(bool debug);
    boolean isInitOk();

    // Callback
    void setDebugPrintCallback(DEBUG_PRINT_CALLBACK_SIGNATURE);
    void setPacketCallback(PACKET_CALLBACK_SIGNATURE);
    void setStatusChangedCallback(STATUS_CHANGED_CALLBACK_SIGNATURE);
    void setTemperatureChangedCallback(TEMPERATURE_CHANGED_CALLBACK_SIGNATURE);
    
  private:
    HardwareSerial *serial {nullptr};
    boolean isDebug = false;

    // Init is done completely and marked ready -> ready to send updates
    bool fullInitDone = false;
    bool statusDirty = false;
    bool temperatureDirty = false;

    unsigned long lastRequested = 0;
    unsigned long lastRetryLoop = 0;
    unsigned long lastLiveRequested = 0;
    bool extraPollingStarted = false;
    byte requestQueue[REQUEST_QUEUE_LENGTH] = {};
    byte requestCount = 0;
    byte pendingRequest = 0;
    unsigned long requestSentAt = 0;
    unsigned long statusMutexAt = 0;
    unsigned long lastBusActivity = 0;
    PendingWrite writeQueue[WRITE_QUEUE_LENGTH] = {};
    byte writeCount = 0;
    byte receiveBuffer[VX_MSG_LENGTH] = {};
    byte receiveCount = 0;
    byte extraMisses[EXTRA_REGISTER_COUNT] = {};
    unsigned long extraBackoffAt[EXTRA_REGISTER_COUNT] = {};
    int extraValues[EXTRA_REGISTER_COUNT]; // set to NOT_SET in the constructor

    // lock status (prevent sending and overriding different values until we have received the last)
    boolean statusMutex = false;
    boolean statusAwaitingConfirm = false;
    boolean switchActivationPending = false; // transmitted, waiting for flags06 to show active
    boolean switchCheckPending = false; // command waiting for a flags06 read before transmitting
    unsigned long switchWaitAt = 0; // start of either wait
    unsigned long switchCheckedAt = 0;

    // lock program variable (prevent sending and overriding different values until we have received the last)
    boolean programMutex = false;
    
    // Status data cache
    struct {
      unsigned long updated;

      booleanValue is_on;
      booleanValue is_rh_mode; // TODO: Settings
      booleanValue is_heating_mode;
      booleanValue is_filter;
      booleanValue is_heating;
      booleanValue is_fault;
      booleanValue is_service;

      // TODO: Move to temperature struct
      intValue t_outside;
      intValue t_inside;
      intValue t_exhaust;
      intValue t_incoming;

      // RH
      intValue rh1;
      intValue rh2;

      // CO2
      byteValue co2_hi;
      byteValue co2_lo;

      intValue co2; // Combined from hi + lo bytes

      // 08 variables
      booleanValue is_summer_mode;
      booleanValue is_error;
      booleanValue is_in_motor;
      booleanValue is_front_heating;
      booleanValue is_out_motor;
      booleanValue is_extra_func;
   
      intValue fan_speed;
      intValue default_fan_speed;

      intValue service_period;
      intValue service_counter;
      intValue heating_target;

      // 06 variables
      booleanValue is_switch_active;

      // full byte messages
      intValue status; // full status message
      intValue variable08; // full 08 message
      intValue flags06; // full flags 06 message
    } data = {};

    // Settings data cache
    struct { 
      booleanValue is_boost_setting; // boost (1) or fireplace (0)
     
      intValue program; // full program (0xAA) message
    } settings = {};
    
    PACKET_CALLBACK_SIGNATURE {nullptr};
    STATUS_CHANGED_CALLBACK_SIGNATURE {nullptr};
    DEBUG_PRINT_CALLBACK_SIGNATURE {nullptr};
    TEMPERATURE_CHANGED_CALLBACK_SIGNATURE { nullptr };

    // Status setter
    boolean setStatusVariable(byte variable, byte value);

    // generic setter
    bool setVariable(byte variable, byte value, byte target);
    bool setVariable(byte variable, byte value);
    bool scheduleWrite(byte variable, byte value, byte target, byte kind, int decoded);
    void transmitVariable(byte variable, byte value, byte target);
    void applyWriteCache(const PendingWrite &cmd);
    void failWrite(const PendingWrite &cmd, const char *reason);
    void publishCommandResult(const char *result, byte variable, const char *reason);
    boolean isBusBusy();
    void processWriteQueue();
    void processSwitchActivation();
    void startSwitchWait();
    void clearSwitchActivation();
  
    // requests
    void sendStatusReq();
    void sendIO08Req();
    void sendFlags06Req();
    void sendInsideTempReq();
    void sendOutsideTempReq();
    void sendIncomingTempReq();
    void sendExhaustTempReq();
    void sendFanSpeedReq();
    void sendDefaultFanSpeedReq();
    void sendServicePeriodReq();
    void sendHeatingTargetReq();
    void sendRhReq();
    void sendServiceCounterReq();
    void sendProgramReq();

    // error handling
    void retryLoop();
    void sendMissingRequests();

    // generic request
    void requestVariable(byte variable);
    void processRequestQueue();
    int extraIndex(byte variable);
    void noteRequestTimeout(byte variable, unsigned long now);
    boolean isBackedOff(byte variable, unsigned long now);
    void requestLiveRegisters();
    void requestSettingRegisters();

    // conversions
    static byte fanSpeed2Hex(int fan);
    static int hex2FanSpeed(byte hex);
    static int ntc2Cel(byte ntc);
    static byte cel2Ntc(int cel);
    static int hex2Rh(byte hex);
    static byte htCel2Hex(int htCel);

    // read and decode messages
    boolean readMessage(byte message[]);
    void decodeMessage(const byte message[]);
    void decodeStatus(byte status);
    void decodeVariable08(byte variable08);
    void decodeFlags06(byte flags06);
    void decodeProgram(byte program);


    // helpers
    unsigned long checkChange(boolean* oldValue, boolean newValue);
    unsigned long checkChange(int* oldValue, int newValue);
    static byte calculateCheckSum(const byte message[]);
    bool validateCheckSum(const byte message[]);

    bool isStatusInitDone(); // Checks that all init poll requests has been done
    bool isTemperatureInitDone(); // Checks that all temperature values has been received at once
    
    // Checks if status has been changed (heating mode, etc..)
    void checkStatusChange(boolean* oldValue, boolean newValue);
    void checkStatusChange(int* oldValue, int newValue);
    
    // Checks if a push value has been changed (temp, CO2, RH)
    void checkValueChange(int* oldValue, int newValue);
    void checkValueChange(int *oldValue, int newValue, unsigned long* lastReceived);

    void checkSettingsChange(boolean* oldValue, boolean newValue);

    void handleCo2TotalValue(byte hi, byte low);
};

#endif
