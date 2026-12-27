#!/bin/sh
# Compiles every source once with arm-none-eabi-gcc, for the settings given in the
# environment. CI calls it for each core, RTOS, module and set of parts.
#
#   CPU=cortex-m4 RTOS=NONE MODULE=SIM800 POWER=KEY PARTS="SMS TCP" sh test/arm_build.sh
#
# atc and osal are taken from ATC and OSAL, by default the folders atc and osal at the
# top of this repository, where CI puts them.
set -e

root=$(cd "$(dirname "$0")/.." && pwd)
atc=$(cd "${ATC:-$root/atc}" && pwd)
osal=$(cd "${OSAL:-$root/osal}" && pwd)

all="SMS CALL TCP UDP HTTP FTP MQTT FILE AUDIO BT BT_PHONE BT_MUSIC BT_FILE BLE"
parts=${PARTS-$all}
uses=
for part in $all; do
    case " $parts " in
        *" $part "*) uses="$uses -DCELL_USE_$part=1" ;;
        *)           uses="$uses -DCELL_USE_$part=0" ;;
    esac
done

out=$(mktemp -d)
trap 'cd "$root" && rm -rf "$out"' EXIT

cd "$out"
arm-none-eabi-gcc -c "$root"/src/*.c \
    -mthumb -mcpu="${CPU:-cortex-m4}" -std=c11 -Os \
    -Wall -Wextra -Wpedantic -Werror -Wundef \
    -I"$root/test/stub" -I"$atc/src" -I"$osal/src" -I"$osal/test/stub" \
    -DOSAL_CONFIG_H -DOSAL_RTOS=OSAL_RTOS_"${RTOS:-NONE}" \
    -DCELL_CONFIG_H -DCELL_MODULE=CELL_MODULE_"${MODULE:-SIM800}" \
    -DCELL_UART=huart1 -DCELL_MEMORY_SIZE=1280U \
    -DCELL_POWER=CELL_POWER_"${POWER:-KEY}" -DCELL_AUTO_ON=1 \
    -DCELL_POWER_PORT=CELL_PWR_GPIO_Port -DCELL_POWER_PIN=CELL_PWR_Pin \
    -DCELL_POWER_LEVEL=GPIO_PIN_SET -DCELL_SMS_SIZE=512U -DCELL_MQTT_SIZE=512U $uses

if [ -n "$SIZE" ]; then
    arm-none-eabi-size -t ./*.o
fi
