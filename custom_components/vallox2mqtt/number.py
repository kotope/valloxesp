"""Vallox2mqtt number entities (writable extra registers)"""
import logging

from homeassistant.components.number import NumberEntity, NumberMode
from homeassistant.const import PERCENTAGE, EntityCategory
from homeassistant.helpers.dispatcher import async_dispatcher_connect

from . import DOMAIN, SIGNAL_STATE_UPDATED

_LOGGER = logging.getLogger(__name__)

MOTOR_PERCENT_MIN = 0
MOTOR_PERCENT_MAX = 100


async def async_setup_entry(hass, entry, async_add_devices):
    """Setup number platform."""
    async_add_devices([
        # 0xB0 / 0xB1: disabled by default, user enables from entity settings.
        ValloxDigitNumber(hass, entry, "Motor In Percent", 'motor_in_percent', "mdi:fan-chevron-down"),
        ValloxDigitNumber(hass, entry, "Motor Out Percent", 'motor_out_percent', "mdi:fan-chevron-up"),
    ])


class ValloxDigitNumber(NumberEntity):
    """Percentage setting that is read from and written to the Vallox bus."""

    _attr_should_poll = False
    _attr_entity_registry_enabled_default = False
    _attr_entity_category = EntityCategory.CONFIG
    _attr_native_min_value = MOTOR_PERCENT_MIN
    _attr_native_max_value = MOTOR_PERCENT_MAX
    _attr_native_step = 1
    _attr_native_unit_of_measurement = PERCENTAGE
    _attr_mode = NumberMode.SLIDER

    def __init__(self, hass, entry, fname, attr_name, icon=None):
        self._vallox2mqtt = hass.data[DOMAIN][entry.entry_id]
        self._config_entry = entry
        self._key = attr_name
        self._fname = fname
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
        """Send the new percentage; state follows from the firmware's next state packet."""
        percent = int(round(value))
        if not MOTOR_PERCENT_MIN <= percent <= MOTOR_PERCENT_MAX:
            _LOGGER.warning("Ignoring out of range %s value %s", self._key, value)
            return
        await self._vallox2mqtt._publish_setting(self._key, percent)
