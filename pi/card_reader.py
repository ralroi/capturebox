# File version: 1
"""
CaptureBox — card_reader.py
Reads the ID of a card with the RC522 reader on the Pi (SPI 0, chip select 0).

Gives the COMPLETE card ID, exactly as the boxes do (e.g. 04-82-75-FA-B2-1A-90).
The mfrc522 library stops after the first part of a 7-byte ID (88-04-82-75), so the
boxes did not recognise cards that were registered on the Pi.
Only the ID is read: nothing is read from or written to the card's memory.
"""
import threading
import time

_lock = threading.Lock()          # one scan at a time, whatever the number of browsers

# RC522 registers
COMMAND, COM_IRQ, ERROR, FIFO, FIFO_LEVEL = 0x01, 0x04, 0x06, 0x09, 0x0A
BIT_FRAMING, COLL, MODE, TX_CONTROL, TX_ASK = 0x0D, 0x0E, 0x11, 0x14, 0x15
RF_CFG, T_MODE, T_PRESCALER, T_RELOAD_H, T_RELOAD_L, VERSION = 0x26, 0x2A, 0x2B, 0x2C, 0x2D, 0x37


class ReaderError(Exception):
    """The reader itself cannot be used (not wired, SPI off, ...)."""


def crc_a(data):
    crc = 0x6363
    for b in data:
        b ^= crc & 0xFF
        b = (b ^ (b << 4)) & 0xFF
        crc = (crc >> 8) ^ (b << 8) ^ (b << 3) ^ (b >> 4)
    return [crc & 0xFF, crc >> 8]


class RC522:
    def __init__(self, spi):
        self.spi = spi

    def wr(self, reg, val):
        self.spi.xfer2([(reg << 1) & 0x7E, val])

    def rd(self, reg):
        return self.spi.xfer2([((reg << 1) & 0x7E) | 0x80, 0])[1]

    def start(self):
        if self.rd(VERSION) in (0x00, 0xFF):
            raise ReaderError('The card reader does not answer. Check its wires.')
        self.wr(COMMAND, 0x0F)                       # soft reset
        time.sleep(0.05)
        for reg, val in ((T_MODE, 0x80), (T_PRESCALER, 0xA9),      # give up after 25 ms
                         (T_RELOAD_H, 0x03), (T_RELOAD_L, 0xE8),
                         (TX_ASK, 0x40), (MODE, 0x3D), (RF_CFG, 0x70), (COLL, 0x00)):
            self.wr(reg, val)
        self.wr(TX_CONTROL, self.rd(TX_CONTROL) | 0x03)            # antenna on
        time.sleep(0.006)                            # let the card power up

    def stop(self):
        self.wr(TX_CONTROL, self.rd(TX_CONTROL) & ~0x03)           # antenna off

    def ask(self, data, bits=0):
        """Send bytes to the card, return its answer or None."""
        self.wr(COMMAND, 0x00)
        self.wr(COM_IRQ, 0x7F)
        self.wr(FIFO_LEVEL, 0x80)
        for b in data:
            self.wr(FIFO, b)
        self.wr(BIT_FRAMING, bits)
        self.wr(COMMAND, 0x0C)                       # send and receive
        self.wr(BIT_FRAMING, bits | 0x80)
        end = time.monotonic() + 0.06
        while True:
            irq = self.rd(COM_IRQ)
            if irq & 0x30:
                break
            if irq & 0x01 or time.monotonic() > end:
                return None
        if self.rd(ERROR) & 0x1B:                    # overflow, collision, parity, protocol
            return None
        return [self.rd(FIFO) for _ in range(self.rd(FIFO_LEVEL))]

    def card(self):
        """(ID bytes, SAK) of the card on the reader, or None."""
        if len(self.ask([0x52], bits=7) or []) != 2:
            return None
        uid = []
        for level in (0x93, 0x95, 0x97):             # IDs of 4, 7 or 10 bytes
            part = self.ask([level, 0x20])
            if not part or len(part) != 5 or part[0] ^ part[1] ^ part[2] ^ part[3] != part[4]:
                return None
            frame = [level, 0x70] + part
            sak = self.ask(frame + crc_a(frame))
            if not sak or len(sak) != 3 or crc_a(sak[:1]) != sak[1:]:
                return None
            if not sak[0] & 0x04:
                return uid + part[:4], sak[0]
            uid += part[1:4]                         # part[0] only says "there is more"
        return None


def card_type(uid, sak):
    """Same rules as the boxes (nfc.h)."""
    if sak & 0x20 or (len(uid) == 4 and uid[0] == 0x08):
        return 'bankcard'                            # bank card, phone or random ID
    return 'ntag' if len(uid) == 7 else 'mifare'


def _open():
    try:
        import spidev
        spi = spidev.SpiDev()
        spi.open(0, 0)
    except ImportError:
        raise ReaderError('spidev is not installed')
    except OSError:
        raise ReaderError('SPI is switched off on the Pi (raspi-config, Interface Options)')
    spi.max_speed_hz = 1000000
    return spi


def scan(wait=0.3):
    """Look for a card for `wait` seconds. Returns (ID, type), or (None, None)."""
    with _lock:
        spi = _open()
        try:
            r = RC522(spi)
            r.start()
            try:
                end = time.monotonic() + wait
                while True:
                    found = r.card()
                    if found:
                        uid, sak = found
                        return '-'.join('%02X' % b for b in uid), card_type(uid, sak)
                    if time.monotonic() > end:
                        return None, None
                    time.sleep(0.02)
            finally:
                r.stop()
        finally:
            spi.close()


def check():
    """None when the reader answers, otherwise what is wrong."""
    try:
        with _lock:
            spi = _open()
            try:
                if RC522(spi).rd(VERSION) in (0x00, 0xFF):
                    return 'The card reader does not answer. Check its wires.'
            finally:
                spi.close()
    except ReaderError as e:
        return str(e)
    return None


if __name__ == '__main__':
    print('Reader:', check() or 'OK', '- hold a card near it (10 seconds)')
    print(scan(10))
