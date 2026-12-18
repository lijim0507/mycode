# 模块清单：isotp
# ISO-TP 通过发送回调交给调用方，CanIf 是唯一的 CAN 发送出口。

set(DEMO_MODULE_FILES
    "${DEMO_MODULE_ROOT}/protocols/isotp/core/isotp.c"
)
set(DEMO_MODULE_INCLUDES
    "${DEMO_MODULE_ROOT}/protocols/isotp/include"
    "${DEMO_MODULE_ROOT}/protocols/isotp/core"
)
set(DEMO_MODULE_DEPENDS "")
