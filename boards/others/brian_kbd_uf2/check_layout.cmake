# SPDX-License-Identifier: Apache-2.0

# board.cmake runs after devicetree and Kconfig. Fail closed if sysbuild or
# application options would turn this into a different boot/flash layout.
if(CONFIG_PARTITION_MANAGER_ENABLED OR CONFIG_BOOTLOADER_MCUBOOT OR CONFIG_SECURE_BOOT)
  message(FATAL_ERROR
    "brian_kbd_uf2 requires fixed DTS partitions and the installed Adafruit bootloader. "
    "Disable Partition Manager, MCUboot and NCS secure boot (also in sysbuild).")
endif()

if(NOT CONFIG_USE_DT_CODE_PARTITION OR NOT CONFIG_BUILD_OUTPUT_BIN OR
   NOT CONFIG_BUILD_OUTPUT_UF2 OR NOT CONFIG_XIP)
  message(FATAL_ERROR
    "brian_kbd_uf2 requires USE_DT_CODE_PARTITION, BUILD_OUTPUT_BIN, BUILD_OUTPUT_UF2 and XIP.")
endif()

if(NOT DEFINED CONFIG_FLASH_LOAD_OFFSET OR NOT DEFINED CONFIG_FLASH_LOAD_SIZE)
  message(FATAL_ERROR "brian_kbd_uf2 requires FLASH_LOAD_OFFSET/SIZE from its fixed DTS partitions.")
endif()

if(NOT CONFIG_FLASH_LOAD_OFFSET EQUAL 0x1000 OR
   NOT CONFIG_FLASH_LOAD_SIZE EQUAL 0xe9000 OR
   NOT CONFIG_ROM_START_OFFSET EQUAL 0)
  message(FATAL_ERROR
    "brian_kbd_uf2 requires vectors at 0x1000 and application end at 0xEA000 (MBR only, no S140).")
endif()

if(CONFIG_BUILD_OUTPUT_UF2_USE_FLASH_BASE OR CONFIG_BUILD_OUTPUT_UF2_USE_FLASH_OFFSET)
  message(FATAL_ERROR "UF2 must use FLASH_LOAD_OFFSET directly, without base/offset adjustments.")
endif()
if(NOT CONFIG_BUILD_OUTPUT_UF2_FAMILY_ID STREQUAL "0xada52840")
  message(FATAL_ERROR "brian_kbd_uf2 requires the nRF52840 UF2 application family ID 0xada52840.")
endif()

# Settings must not fall back to the old 0xF8000 partition inside the bootloader.
dt_chosen(settings_path PROPERTY "zephyr,settings-partition")
if(NOT settings_path)
  message(FATAL_ERROR "brian_kbd_uf2 requires zephyr,settings-partition in DTS.")
endif()
dt_reg_addr(settings_address PATH "${settings_path}")
dt_reg_size(settings_size PATH "${settings_path}")
if(NOT settings_address EQUAL 0xea000 OR NOT settings_size EQUAL 0xa000)
  message(FATAL_ERROR "brian_kbd_uf2 requires Settings/NVS at [0xEA000, 0xF4000).")
endif()
