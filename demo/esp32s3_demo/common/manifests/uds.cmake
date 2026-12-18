# 模块清单：uds
# UDS 依赖 ISO-TP；Flash/复位/通信控制/DTC 等 port 函数由应用层实现。

set(DEMO_MODULE_FILES
    "${DEMO_MODULE_ROOT}/protocols/uds/core/uds.c"
    "${DEMO_MODULE_ROOT}/protocols/uds/core/uds_service.c"
)
set(DEMO_MODULE_INCLUDES
    "${DEMO_MODULE_ROOT}/protocols/uds/include"
    "${DEMO_MODULE_ROOT}/protocols/uds/core"
    "${DEMO_MODULE_ROOT}/protocols/uds/port"
)
set(DEMO_MODULE_DEPENDS isotp)
