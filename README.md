# touch-ot

<img src="icon.jpg" width="200">

ot/ics test lab - simulating plc, iot controller, and building automation devices using raspberry pi 5 and esp32. useful for learning industrial protocols (modbus, s7, bacnet, mqtt) or testing security scanners.

![setup](setup.jpg)

## devices

### raspberry pi 5 (192.168.0.74)

multi-protocol ot simulator. one device exposing multiple services like a real plc/scada server.

![raspberry pi 5](raspi5.jpg)

| port | protocol | service | description |
|------|----------|---------|-------------|
| 22 | tcp | ssh | remote access |
| 102 | tcp | siemens s7 (snap7) | simulates siemens cpu 315-2 pn/dp |
| 161 | udp | snmp (snmpd) | network device management |
| 502 | tcp | modbus tcp (pymodbus) | simulates plc, holding registers + coils |
| 1883 | tcp | mqtt (mosquitto) | iot gateway/broker, anonymous access |
| 5353 | udp | mdns (avahi) | service discovery |
| 47808 | udp | bacnet/ip (bac0) | building automation controller |

connection: wifi to router

### esp32 devkitc v4 (192.168.0.243)

real iot device with physical sensors + actuators, connected via w5500 ethernet.

![esp32 web ui](esp32_webui.png)

| port | protocol | service | description |
|------|----------|---------|-------------|
| 1111 | tcp | http | status page (device info, sensors, relay control) |
| 1234 | tcp | modbus tcp | holding registers (temp, humidity), coils (relays), mei, report slave id |

attached components:
- w5500 ethernet module (spi) - lan connection to router
- dht22 - temperature + humidity sensor (hr[0] = temp*10, hr[1] = hum*10)
- relay 4ch 30a - actuator, controlled via modbus write coil or http
- lcd 1602 i2c - local status display (not yet wired)

connection: ethernet (w5500) to router via lan cable

## esp32 wiring

all connections use female-to-female except those going to the breadboard (female-to-male).
breadboard is only used for power distribution (5v, 3.3v, gnd).

### w5500 -> esp32 (spi)
| w5500 | esp32 |
|-------|-------|
| sck | gpio 18 |
| mo (mosi) | gpio 23 |
| mi (miso) | gpio 19 |
| cs | gpio 5 |
| v (3.3v) | breadboard + rail top (3.3v) |
| g (gnd) | breadboard - rail (gnd) |

### dht22 -> esp32
| dht22 | destination |
|-------|-------------|
| pin 1 (vcc) | breadboard + rail top (3.3v) |
| pin 2 (data) | esp32 gpio 4 |
| pin 3 | skip |
| pin 4 (gnd) | breadboard - rail (gnd) |

### relay 4ch -> esp32
| relay | destination |
|-------|-------------|
| vcc | breadboard + rail bottom (5v) |
| gnd | breadboard - rail (gnd) |
| ch1 in1 | esp32 gpio 16 |
| ch2 in2 | esp32 gpio 17 |
| ch3 in3 | esp32 gpio 25 |
| ch4 in4 | esp32 gpio 26 |

### lcd 1602 i2c -> esp32 (not yet wired)
| lcd | esp32 |
|-----|-------|
| vcc | breadboard + rail bottom (5v) |
| gnd | breadboard - rail (gnd) |
| sda | gpio 21 |
| scl | gpio 22 |

### breadboard power distribution
| esp32 pin | breadboard | purpose |
|-----------|-----------|---------|
| gnd | - rail top (blue) | ground for all components |
| 3u3 | + rail top (red) | 3.3v for w5500 + dht22 |
| 5v | + rail bottom (red) | 5v for relay + lcd |
| jumper | - rail top to - rail bottom | bridge gnd between rails |

## raspberry pi 5 setup

### install services
```bash
sudo apt update && sudo apt upgrade -y
sudo apt install -y snmpd snmp mosquitto mosquitto-clients avahi-daemon libsnap7-dev python3-pip python3-venv git build-essential

# venv + python libs
python3 -m venv ~/ot-sim
source ~/ot-sim/bin/activate
pip install python-snap7 BAC0 pymodbus

# openplc (optional, also uses port 502 but more realistic)
git clone https://github.com/thiagoralves/OpenPLC_v3.git
cd OpenPLC_v3 && ./install.sh linux
```

### server scripts
scripts are in `rpi5_scripts/`:
- `modbus_server.py` - modbus tcp server on port 502 (pymodbus async)
- `s7_server.py` - siemens s7 server on port 102 (snap7)
- `bacnet_server.py` - bacnet/ip server on port 47808 (bac0)

### systemd services
copy service files to systemd:
```bash
sudo cp rpi5_scripts/*-sim.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now modbus-sim s7-sim bacnet-sim
```

### mosquitto config (allow external access)
```bash
sudo cp rpi5_scripts/mosquitto_external.conf /etc/mosquitto/conf.d/external.conf
sudo systemctl restart mosquitto
```

### verify all services
```bash
for svc in modbus-sim s7-sim bacnet-sim mosquitto snmpd avahi-daemon; do
  echo "$svc: $(systemctl is-active $svc)"
done
```

## esp32 setup

### flash firmware
1. open `esp32_firmware/esp32_ot_firmware/esp32_ot_firmware.ino` in arduino ide
2. board: esp32 dev module
3. port: /dev/ttyUSB0 (may need `sudo chmod 666 /dev/ttyUSB0`)
4. upload speed: 115200 (if 921600 fails)
5. upload, hold boot button if needed

### required arduino libraries
- ethernet (by arduino)
- dht sensor library (by adafruit)
- liquidcrystal i2c (by frank de brabander)
- esp32 board package (by espressif systems)

### brltty issue (ubuntu)
if /dev/ttyUSB0 doesn't appear:
```bash
sudo systemctl stop brltty-udev
sudo systemctl disable brltty-udev
sudo systemctl mask brltty-udev
# unplug and replug usb
```

## testing from laptop

### modbus tcp - esp32
```python
from pymodbus.client import ModbusTcpClient
client = ModbusTcpClient('192.168.0.243', port=1234, timeout=5)
client.connect()
result = client.read_holding_registers(address=0, count=3)
print(f'temp: {result.registers[0] / 10.0} C')
print(f'humidity: {result.registers[1] / 10.0} %')
client.write_coil(address=0, value=True)   # relay 1 on
client.write_coil(address=0, value=False)  # relay 1 off
client.close()
```

### modbus tcp - raspberry pi
```python
from pymodbus.client import ModbusTcpClient
client = ModbusTcpClient('192.168.0.74', port=502, timeout=5)
client.connect()
result = client.read_holding_registers(address=0, count=3)
# mei supported - returns vendor, model, firmware
client.close()
```

### siemens s7 - raspberry pi
```python
import snap7
client = snap7.Client()
client.connect('192.168.0.74', 0, 1)
info = client.get_cpu_info()
print(f'module: {info.ModuleTypeName.decode().strip()}')
data = client.db_read(1, 0, 10)
client.disconnect()
```

### bacnet/ip - raspberry pi
```python
import socket
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.settimeout(2)
# bacnet whois
packet = bytes([0x81, 0x0a, 0x00, 0x08, 0x01, 0x00, 0x10, 0x08])
sock.sendto(packet, ('192.168.0.74', 47808))
data, addr = sock.recvfrom(1024)
print(f'got {len(data)} bytes from {addr}')
sock.close()
```

### mqtt - raspberry pi
```bash
# subscribe
mosquitto_sub -h 192.168.0.74 -t "test/#" &
# publish
mosquitto_pub -h 192.168.0.74 -t "test/sensor" -m '{"temp": 25.5}'
```

## wireshark capture

pcap files are stored in `pcap/`.
- capture interface: `wlp0s20f3` (wifi) - traffic to rpi and esp32
- capture filter: `host 192.168.0.243 or host 192.168.0.74`

### display filters
| filter | traffic |
|--------|---------|
| `modbus` | modbus tcp (needs decode as: port 1234 -> modbus/tcp) |
| `s7comm` | siemens s7 |
| `bacnet` | bacnet/ip |
| `mqtt` | mqtt |
| `tcp.port == 1234` | modbus to esp32 |
| `tcp.port == 502` | modbus to rpi |
| `tcp.port == 102` | s7 to rpi |
| `udp.port == 47808` | bacnet to rpi |
| `tcp.port == 1883` | mqtt to rpi |

### decode non-standard port in wireshark
modbus on port 1234 won't auto-detect. fix:
1. analyze -> decode as
2. add: tcp port 1234 -> modbus/tcp
3. ok

## modbus protocol

master-slave (client-server) architecture:
- master (client): laptop / scanner - sends requests
- slave (server): esp32, rpi - responds to requests

function codes supported by esp32:
| fc | name | purpose |
|----|------|---------|
| 0x01 | read coils | read relay states |
| 0x03 | read holding registers | read sensor data |
| 0x05 | write single coil | toggle relay on/off |
| 0x11 | report slave id | device identity string |
| 0x2b | mei (read device id) | vendor, model, firmware |

esp32 holding register map:
| register | content | format |
|----------|---------|--------|
| 0 | temperature | value * 10 (31.9C = 319) |
| 1 | humidity | value * 10 (71.0% = 710) |
| 2 | relay bitmask | bit 0-3 = relay 1-4 |

## file structure

```
touch-ot/
├── README.md
├── setup.jpg
├── raspi5.jpg
├── esp32_webui.png
├── icon.jpg
├── esp32_firmware/
│   └── esp32_ot_firmware/
│       └── esp32_ot_firmware.ino
├── rpi5_scripts/
│   ├── modbus_server.py
│   ├── s7_server.py
│   ├── bacnet_server.py
│   ├── modbus-sim.service
│   ├── s7-sim.service
│   ├── bacnet-sim.service
│   └── mosquitto_external.conf
└── pcap/
```
