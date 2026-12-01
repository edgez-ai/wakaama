# STM32N6/ThreadX/lwIP integration; board HAL include paths come from NE302.
EDGEZ_WAKAAMA_ROOT := $(patsubst %/examples/device/ports/stm32n6/ne302.mk,%,$(lastword $(MAKEFILE_LIST)))
EDGEZ_DEVICE_ROOT := $(EDGEZ_WAKAAMA_ROOT)/examples/device
CFLAGS += -DEDGEZ_DEVICE_DRIVER=1 -DLWM2M_CLIENT_MODE -DLWM2M_LITTLE_ENDIAN -DLWM2M_SUPPORT_TLV
CFLAGS += -DLWM2M_COAP_DEFAULT_BLOCK_SIZE=256 -DLWM2M_COAP_MAX_MESSAGE_SIZE=1024
CFLAGS += -DLWM2M_COAP_DEFAULT_MAX_RETRANSMIT=4 -DLWM2M_COAP_SEPARATE_TIMEOUT=15
C_INCLUDES += -I$(EDGEZ_WAKAAMA_ROOT)/include -I$(EDGEZ_WAKAAMA_ROOT)/core -I$(EDGEZ_WAKAAMA_ROOT)/coap
C_INCLUDES += -I$(EDGEZ_DEVICE_ROOT)/common -I$(EDGEZ_DEVICE_ROOT)/ports/stm32n6
C_SOURCES += $(wildcard $(EDGEZ_DEVICE_ROOT)/common/*.c $(EDGEZ_DEVICE_ROOT)/ports/stm32n6/*.c)
C_SOURCES += $(wildcard $(EDGEZ_WAKAAMA_ROOT)/core/*.c $(EDGEZ_WAKAAMA_ROOT)/data/*.c)
C_SOURCES += $(wildcard $(EDGEZ_WAKAAMA_ROOT)/coap/*.c $(EDGEZ_WAKAAMA_ROOT)/coap/er-coap-13/*.c)
C_SOURCES += $(EDGEZ_WAKAAMA_ROOT)/examples/client/common/object_security.c
C_SOURCES += $(EDGEZ_WAKAAMA_ROOT)/examples/client/common/object_server.c
LDFLAGS += -Wl,--wrap=lwm2m_data_serialize
