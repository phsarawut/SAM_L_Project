# Prompt สำหรับให้ ChatGPT สร้างแอป Lazarus Pascal บน macOS

ช่วยสร้างโปรแกรม Desktop ด้วย Lazarus / Free Pascal บน macOS สำหรับคุยกับบอร์ด Microchip SAM L21 Xplained Pro ผ่าน TARGET USB CDC ACM โดยใช้ serial port

รายละเอียดฝั่ง MCU:
- Board: ATSAML21-XPRO-B / ATSAML21J18B
- Serial: TARGET USB CDC ACM ของ ATSAML21J18B โดยตรง เช่น `/dev/cu.usbmodem000000011`
- ไม่ใช้ EDBG Virtual COM แล้ว
- ไม่ต้องใช้ DTR เพื่อ enable transport
- จอ: ST7789 compatible, resolution 320x240, MCU รับรูปเป็น RGB565 big-endian เท่านั้น ไม่รับ PNG โดยตรง

สิ่งที่แอปต้องทำ:
1. แสดงรายการ serial ports บน macOS เช่น `/dev/cu.usbmodem*`
2. Connect / Disconnect serial โดยตั้งค่า 115200 8N1 และ DTR=True
3. ปุ่ม “Sync Time” ส่งเวลาปัจจุบันจาก macOS ไปยัง MCU
4. ปุ่ม “Load PNG” ให้เลือกไฟล์ PNG จากเครื่อง
5. แสดง preview รูป PNG ในแอป
6. Resize/crop รูปเป็น 320x240
7. แปลง pixel เป็น RGB565 big-endian
8. ปุ่ม “Send Background” ส่งรูปไปยัง MCU ทีละ chunk และแสดง progress bar
9. รอ ACK จาก MCU หลังส่งทุก command/chunk ถ้าไม่ได้ ACK ให้ timeout และแจ้ง error
10. เพิ่ม UI สำหรับเลือกสีตัวเลขนาฬิกา เช่น color button/color dialog หรือ preset swatches
11. ปุ่ม “Set Clock Color” ส่งสีตัวเลขไปยัง MCU ด้วย command `$20`

Serial protocol:
- Frame format:
  - byte 0: SOF1 = `$A5`
  - byte 1: SOF2 = `$5A`
  - byte 2: CMD
  - byte 3: LEN low byte
  - byte 4: LEN high byte
  - byte 5..N: PAYLOAD
  - last byte: CHECKSUM
- CHECKSUM = ผลบวกแบบ 8-bit ของ `CMD + LEN_LO + LEN_HI + payload ทุก byte`
- Max payload = 256 bytes
- Response frame จาก MCU ใช้ `CMD or $80` และ payload 1 byte เป็น status

Commands:
- `CMD_SET_TIME = $01`
  - payload 6 bytes: `year, month, day, hour, minute, second`
  - year เป็นเลข 0..99 เช่น 2026 ส่ง 26
- `CMD_BG_BEGIN = $10`
  - payload 4 bytes little-endian: width=320, height=240
  - width bytes: `320 and $FF`, `320 shr 8`
  - height bytes: `240 and $FF`, `240 shr 8`
- `CMD_BG_DATA = $11`
  - payload เป็น RGB565 big-endian, ความยาวต้องเป็นเลขคู่ และไม่เกิน 256 bytes
  - แนะนำส่งครั้งละ 256 bytes = 128 pixels
- `CMD_BG_END = $12`
  - payload empty
- `CMD_SET_CLOCK_COLOR = $20`
  - payload 2 bytes RGB565 big-endian
  - ใช้เปลี่ยนสีตัวเลขเวลา, วันที่, colon และขีดคั่นวันที่
  - ตัวอย่างสีเขียว: `07 E0`
  - ตัวอย่างสีขาว: `FF FF`
  - ตัวอย่างสีแดง: `F8 00`
  - MCU ตอบ ACK command `$A0`
- `CMD_PING = $7F`
  - payload empty ใช้ทดสอบการเชื่อมต่อ

Status:
- `$00` OK
- `$01` BAD_LENGTH
- `$02` NOT_READY
- `$03` BAD_ARG

RGB888 to RGB565 big-endian:
```pascal
rgb565 := ((r and $F8) shl 8) or ((g and $FC) shl 3) or (b shr 3);
payload[i] := (rgb565 shr 8) and $FF;
payload[i+1] := rgb565 and $FF;
```

ขอให้สร้าง Lazarus project ที่ใช้งานได้จริงบน macOS:
- ระบุ dependency สำหรับ serial port library ที่แนะนำ เช่น Synaser / LazSerial หรือวิธีใช้ FPC serial ที่เหมาะกับ macOS
- มี form UI: port combo, refresh, connect, sync time, load png, send background, progress bar, log memo
- เพิ่ม UI เลือกสีนาฬิกาและส่ง command `CMD_SET_CLOCK_COLOR`
- เขียนโค้ด Pascal ให้ครบ: open serial, build frame, checksum, send frame, read ACK frame, convert PNG to RGB565, chunk sender, RGB888-to-RGB565 สำหรับ clock color
- ถ้าใช้ library ภายนอก ให้บอกขั้นตอนติดตั้งบน macOS อย่างละเอียด
