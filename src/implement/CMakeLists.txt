idf_component_register(
    SRCS "adapt.c" "frame.c" "phy.c" "protocol_rx.c" "protocol_tx.c" "ternary.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio
)
