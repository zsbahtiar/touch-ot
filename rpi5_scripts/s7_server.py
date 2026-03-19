import time
import signal
import sys
import ctypes
import snap7

def main():
    server = snap7.Server()
    size = 1024
    DB1 = (snap7.WordLen.Byte.ctype * size)()
    DB2 = (snap7.WordLen.Byte.ctype * size)()

    server.register_area(snap7.SrvArea.DB, 1, DB1)
    server.register_area(snap7.SrvArea.DB, 2, DB2)

    server.start(tcp_port=102)
    print('S7 server running on port 102')

    def shutdown(sig, frame):
        print('Shutting down S7 server...')
        server.stop()
        server.destroy()
        sys.exit(0)

    signal.signal(signal.SIGINT, shutdown)
    signal.signal(signal.SIGTERM, shutdown)

    while True:
        event = server.pick_event()
        if event:
            print(f'S7 event: {server.event_text(event)}')
        time.sleep(1)

if __name__ == '__main__':
    main()
