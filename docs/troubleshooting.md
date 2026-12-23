# Troubleshooting

## The Raspberry Pi website doesn't load

```bash
sudo systemctl status capturebox
```
If it says "failed", restart it:
```bash
sudo systemctl restart capturebox
```
Then check what went wrong:
```bash
journalctl -u capturebox -n 30 --no-pager
```

## A box doesn't show up on the scoreboard website

- Make sure the box is turned on and connected to WiFi (check the small lights — a steady color usually means it's connected).
- Make sure the Raspberry Pi's address in the box's settings (`config.h`) is correct.
- Wait at least 30 seconds — boxes only check in every 30 seconds.

## The card reader doesn't detect cards

- Double check the small switches on the card reader: for the red Elechouse board, channel 1 must be ON and channel 2 OFF (I2C mode). Both OFF is serial mode and the reader will not be found. Switch the box off and on again after changing them.
- Make sure the card is held close to the reader — within about 1cm / half an inch.
- Try a different card — some cheap cards don't work well with these readers.

## No sound comes from the box

- Check the memory card is formatted correctly and has a folder called `mp3` with sound files in it.
- Check the wiring on the sound module, especially the resistor on the RX wire.
- Check the sound module has its own power line (5 volts) — it needs more power than the small computer can supply on its own.

## The lights don't turn on

- Check the LEDs are powered from the 5V line, not from the small computer's 3.3V pin.
- Check the resistor is in place on the data wire.
- Check the wires are in the correct order (power, ground, data) — they are easy to mix up.

## Still stuck?

Open an "issue" on the project's GitHub page and describe exactly what you tried and what happened. Include a photo of your wiring if possible.
