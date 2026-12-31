#!/usr/bin/env bash
#
# ลบรายการเพลงชนิด EMK ออกจากฐานข้อมูลของ LyricBox
# (โค้ดเวอร์ชัน 1.0.4 ขึ้นไปรองรับเฉพาะ NCN/HNK/KAR/SMD/MKK แล้ว)
# ไฟล์เพลง EMK ในดิสก์ไม่ถูกลบ — มีเฉพาะแถวในตาราง songs
#
# ใช้: ./remove-emk-songs.sh [พาธฐานข้อมูล]
# ดีฟอลต์: ~/.LyricBox/Data/Database.db3
#
set -euo pipefail

DB="${1:-$HOME/.LyricBox/Data/Database.db3}"

[ -f "$DB" ] || { echo "ไม่พบฐานข้อมูล: $DB" >&2; exit 1; }

python3 - "$DB" <<'PYEOF'
import sqlite3, sys

db = sys.argv[1]
con = sqlite3.connect(db)
try:
    n = con.execute("SELECT COUNT(*) FROM songs WHERE UPPER(songtype) = 'EMK'").fetchone()[0]
    if n == 0:
        print("ไม่มีรายการเพลง EMK ในฐานข้อมูล")
    else:
        con.execute("DELETE FROM songs WHERE UPPER(songtype) = 'EMK'")
        con.commit()
        print(f"ลบรายการเพลง EMK แล้ว {n} รายการ")
finally:
    con.close()
PYEOF