import asyncio
from pymodbus.server import StartAsyncTcpServer
from pymodbus.datastore import (
    ModbusSequentialDataBlock,
    ModbusDeviceContext,
    ModbusServerContext,
)
from pymodbus import ModbusDeviceIdentification, FramerType

async def run_server():
    store = ModbusDeviceContext(
        di=ModbusSequentialDataBlock(0, [0]*100),
        co=ModbusSequentialDataBlock(0, [0, 0, 0, 0] + [0]*96),
        hr=ModbusSequentialDataBlock(0, [255, 600, 0, 0] + [0]*96),
        ir=ModbusSequentialDataBlock(0, [0]*100),
    )
    context = ModbusServerContext(devices=store, single=True)

    identity = ModbusDeviceIdentification()
    identity.VendorName = 'RaspberryPi-OT-Sim'
    identity.ProductCode = 'RPi5-PLC'
    identity.VendorUrl = 'https://example.com'
    identity.ProductName = 'OT Simulator'
    identity.ModelName = 'RPi5-Modbus'
    identity.MajorMinorRevision = '1.0.0'

    print('Modbus TCP server running on port 502')
    await StartAsyncTcpServer(
        context=context,
        identity=identity,
        address=('0.0.0.0', 502),
        framer=FramerType.SOCKET,
    )

asyncio.run(run_server())
