import asyncio
import BAC0
from BAC0.core.devices.local.factory import analog_input, binary_input, character_string

async def main():
    async with BAC0.lite(deviceId=1234, port=47808, localObjName='RPi5-BACnet') as bacnet:
        print('BACnet server running on port 47808, device ID 1234')

        analog_input(
            name='temperature',
            description='Room temperature',
            properties={'units': 'degreesCelsius'},
        )
        analog_input(
            name='humidity',
            description='Room humidity',
            properties={'units': 'percent'},
        )
        binary_input(
            name='alarm_status',
            description='Alarm active flag',
        )
        status_obj = character_string(
            name='device_status',
            description='Device health status',
            presentValue='Normal',
        )

        status_obj.add_objects_to_application(bacnet)

        bacnet['temperature'].presentValue = 25.5
        bacnet['humidity'].presentValue = 60.0

        while True:
            await asyncio.sleep(10)

asyncio.run(main())
