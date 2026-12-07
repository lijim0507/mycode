# 模块清单：can_diag
# ISO-TP 通过发送回调交给调用方，CanIf 是唯一的 CAN 发送出口。
# UDS 的 Flash/复位/通信控制/DTC 等 port 函数由应用层实现。

set(DEMO_MODULE_FILES
    "${DEMO_MODULE_ROOT}/can_diag/isotp/core/isotp.c"
    "${DEMO_MODULE_ROOT}/can_diag/uds/core/uds.c"
    "${DEMO_MODULE_ROOT}/can_diag/uds/core/uds_service.c"
)
set(DEMO_MODULE_INCLUDES
    "${DEMO_MODULE_ROOT}/can_diag/isotp/include"
    "${DEMO_MODULE_ROOT}/can_diag/isotp/core"
    "${DEMO_MODULE_ROOT}/can_diag/uds/include"
    "${DEMO_MODULE_ROOT}/can_diag/uds/core"
    "${DEMO_MODULE_ROOT}/can_diag/uds/port"
)
set(DEMO_MODULE_DEPENDS "")
