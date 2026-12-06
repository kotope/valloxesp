"""Vallox2mqtt number entities (writable extra registers)"""
import logging

from homeassistant.components.number import NumberDeviceClass, NumberEntity, NumberMode
from homeassistant.const import PERCENTAGE, EntityCategory, UnitOfTemperature
from homeassistant.helpers.dispatcher import async_dispatcher_connect

from . import DOMAIN, SIGNAL_STATE_UPDATED

_LOGGER = logging.getLogger(__name__)

MOTOR_PERCENT_MIN = 0
MOTOR_PERCENT_MAX = 100
# Must match VX_BYPASS_SETPOINT_MIN/MAX in the ValloxESP firmware
BYPASS_SETPOINT_MIN = 0
BYPASS_SETPOINT_MAX = 25


async def async_setup_entry(hass, entry, async_add_devices):
    """Setup number platform."""
    async_add_devices([
        # Writable extra registers: disabled by default, user enables from entity settings.
        ValloxDigitNumber(hass, entry, "Motor In Percent", 'motor_in_percent',
                          MOTOR_PERCENT_MIN, MOTOR_PERCENT_MAX, PERCENTAGE, "mdi:fan-chevron-down"),
        ValloxDigitNumber(hass, entry, "Motor Out Percent", 'motor_out_percent',
                          MOTOR_PERCENT_MIN, MOTOR_PERCENT_MAX, PERCENTAGE, "mdi:fan-chevron-up"),
        ValloxDigitNumber(hass, entry, "Bypass Setpoint", 'bypass_setpoint',
                          BYPASS_SETPOINT_MIN, BYPASS_SETPOINT_MAX, UnitOfTemperature.CELSIUS,
                          "mdi:thermometer", NumberDeviceClass.TEMPERATURE, NumberMode.BOX),
    ])


class ValloxDigitNumber(NumberEntity):
    """Integer setting that is read from and written to the Vallox bus."""

    _attr_should_poll = False
    _attr_entity_registry_enabled_default = False
    _attr_entity_category = EntityCategory.CONFIG
    _attr_native_step = 1

    def __init__(self, hass, entry, fname, attr_name, min_value, max_value, unit,
                 icon=None, device_class=None, mode=NumberMode.SLIDER):
        self._vallox2mqtt = hass.data[DOMAIN][entry.entry_id]
        self._config_entry = entry
        self._key = attr_name
        self._fname = fname
        self._attr_native_min_value = min_value
        self._attr_native_max_value = max_value
        self._attr_native_unit_of_measurement = unit
        self._attr_device_class = device_class
        self._attr_mode = mode
        self._attr_icon = icon

    async def async_added_to_hass(self) -> None:
        """Handle being added to home assistant."""
        await super().async_added_to_hass()
        self.async_on_remove(
            async_dispatcher_connect(
                self.hass,
                SIGNAL_STATE_UPDATED,
                self.async_write_ha_state)
        )

    @property
    def unique_id(self):
        """Return a unique ID to use for this entity."""
        return f"{DOMAIN}_{self._key}"

    @property
    def name(self):
        return f"{self._vallox2mqtt._name} {self._fname}"

    @property
    def device_info(self):
        return self._vallox2mqtt.device_info

    @property
    def native_value(self):
        value = self._vallox2mqtt._attrs.get(self._key)
        return value if isinstance(value, (int, float)) else None

    @property
    def available(self) -> bool:
        # Key is omitted until the firmware has received the register.
        return self.native_value is not None

    async def async_set_native_value(self, value: float) -> None:
        """Send the new value; state follows from the firmware's next state packet."""
        rounded = int(round(value))
        if not self.native_min_value <= rounded <= self.native_max_value:
            _LOGGER.warning("Ignoring out of range %s value %s", self._key, value)
            return
        await self._vallox2mqtt._publish_setting(self._key, rounded)
