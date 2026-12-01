CHECKS += check-smartpro-board
#| the TrimUI Smart Pro's plastron board is the Brick's but for its own lines:
#| `smartpro_defconfig` is `brick_defconfig` with its device, name, post-script argument and boot
#| pictures; its
#| `genimage.cfg` the Brick's with `SMARTBOOT` and `smartpro.dtb`; its slot boot the Brick's with
#| `smartpro.dtb` and the Brick's prelude; its boot loader's defconfig has the memory values
#| TrimUI's boot0 leaves on a running Smart Pro (LPDDR4 at 792 MHz, DCDC3 at 1.1 V, the trained
#| DX delays in TPR11 and TPR12, never the header's untrained ones); and the start script runs
#| sppad, never brick-pad, on a Smart Pro, after it drives PD11 (GPIO 107), the pads' 5 V, high,
#| a pin its device tree, as TrimUI's, gives to no node: no `led_power_gpio`, which the Brick's
#| hands to the LED driver
