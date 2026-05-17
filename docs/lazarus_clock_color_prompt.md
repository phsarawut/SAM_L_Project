# Prompt สำหรับให้ ChatGPT แก้แอป Lazarus Pascal: Clock Color

ช่วยแก้แอป Lazarus / Free Pascal บน macOS ที่ใช้คุยกับบอร์ด ATSAML21-XPRO-B ผ่าน TARGET USB CDC `/dev/cu.usbmodemXXXX`

ตอนนี้ firmware เพิ่ม command สำหรับเปลี่ยนสีตัวเลขนาฬิกาแล้ว ขอให้เพิ่ม UI และโค้ดฝั่งแอปให้ครบ

Protocol เดิม:
- Frame: `A5 5A CMD LEN_LO LEN_HI PAYLOAD CHECKSUM`
- `CHECKSUM = (CMD + LEN_LO + LEN_HI + payload ทุก byte) and $FF`
- ACK จาก MCU: `CMD or $80`, payload 1 byte status
- status `$00 = OK`

Command ใหม่:
- `CMD_SET_CLOCK_COLOR = $20`
- payload ยาว 2 bytes เป็น RGB565 big-endian
- MCU ตอบ ACK command `$A0`

ตัวอย่าง frame เปลี่ยนเป็นสีเขียว RGB565 `$07E0`:
- payload: `07 E0`
- checksum = `$20 + $02 + $00 + $07 + $E0 = $09`
- frame:
  `A5 5A 20 02 00 07 E0 09`
- ACK OK ที่คาดหวัง:
  `A5 5A A0 01 00 00 A1`

สิ่งที่ต้องเพิ่มใน Lazarus app:
1. เพิ่มปุ่มหรือ color dialog สำหรับเลือกสีตัวเลขนาฬิกา
2. เพิ่ม preset swatches อย่างน้อย:
   - Green `$07E0`
   - White `$FFFF`
   - Cyan `$07FF`
   - Yellow `$FFE0`
   - Red `$F800`
   - Blue `$001F`
3. แปลงสี RGB888 จาก UI เป็น RGB565:
```pascal
function RGB888ToRGB565(R, G, B: Byte): Word;
begin
  Result := ((Word(R) and $F8) shl 8) or
            ((Word(G) and $FC) shl 3) or
            (Word(B) shr 3);
end;
```
4. ส่ง payload แบบ big-endian:
```pascal
Payload[0] := (Rgb565 shr 8) and $FF;
Payload[1] := Rgb565 and $FF;
```
5. ใช้ฟังก์ชันส่ง frame/รอ ACK เดิมของแอป
6. ถ้า ACK status ไม่ใช่ `$00` ให้ log error
7. ไม่ต้องใช้ DTR เพื่อ enable transport เพราะตอนนี้ใช้ TARGET USB CDC โดยตรง ไม่ใช่ EDBG UART

ขอให้แก้โค้ด Lazarus ให้ใช้งานได้จริง พร้อมระบุไฟล์/เมธอดที่เปลี่ยน และตัวอย่างการทดสอบด้วยปุ่ม Ping แล้วตามด้วย Set Clock Color
