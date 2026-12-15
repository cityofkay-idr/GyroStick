#!/usr/bin/env python3
"""Validate and decode a GyroStick v0.15 capture to CSV (standard library only)."""
import argparse
import csv
import math
import struct
import sys
from pathlib import Path

HEADER = struct.Struct("<8I2Q")
ROW = struct.Struct("<5Q4I20f")
MAGIC = 0x47534331
FIELDS = {
    1: ["raw_x_rad_s", "raw_y_rad_s", "raw_z_rad_s", "acc_x", "acc_y", "acc_z",
        "bias_x_rad_s", "bias_y_rad_s", "bias_z_rad_s", "dt_s"],
    2: ["mapped_x_rad_s", "mapped_y_rad_s", "filtered_x_rad_s", "filtered_y_rad_s",
        "cut_x_rad_s", "cut_y_rad_s", "pre_ad_x", "pre_ad_y", "native_x", "native_y",
        "requested_x", "requested_y", "gain_x", "gain_y", "ad", "noise_mrad_s",
        "window_ms", "actual_x", "actual_y", "ad_margin"],
    3: ["published_x", "published_y"],
    4: ["bias_x_rad_s", "bias_y_rad_s", "bias_z_rad_s"],
}
COMMON = ["time_us", "report_id", "sequence", "device_ns_or_published_seq",
          "buttons", "kind", "source", "flags", "reserved"]
def fnv(data):
    h=2166136261
    for v in data: h=((h^v)*16777619)&0xffffffff
    return h
def decode(path, output):
    data=Path(path).read_bytes()
    if len(data)<HEADER.size: raise ValueError("truncated header")
    magic,ver,head,size,count,dropped,flags,reserved,start,epoch=HEADER.unpack_from(data)
    if (magic,ver,head,size)!=(MAGIC,1,HEADER.size+236,ROW.size) or count>4096 or reserved:
        raise ValueError("invalid capture schema")
    if len(data)!=head+count*size: raise ValueError("truncated or extra data")
    cfg=data[HEADER.size:head]
    words=struct.unpack("<59I",cfg)
    if words[:3]!=(0x47595335,15,236) or fnv(cfg[:-4])!=words[-1]:
        raise ValueError("invalid settings snapshot")
    names=list(dict.fromkeys(name for fields in FIELDS.values() for name in fields))
    writer=csv.DictWriter(output,fieldnames=COMMON+names)
    writer.writeheader()
    previous=0
    for row in ROW.iter_unpack(data[head:]):
        fields=FIELDS.get(row[5])
        if fields is None or row[0]<previous or row[0]>=5000000 or row[8]:
            raise ValueError("invalid event")
        previous=row[0]
        obj=dict(zip(COMMON,row[:9]))
        obj.update(zip(fields,row[9:]))
        writer.writerow(obj)
    print(f"rows={count} dropped={dropped} complete={bool(flags&1)} start_ms={start} epoch={epoch}",file=sys.stderr)
def main():
    p=argparse.ArgumentParser()
    p.add_argument("capture")
    p.add_argument("-o","--output")
    a=p.parse_args()
    if a.output:
        with open(a.output,"w",newline="",encoding="utf-8") as out: decode(a.capture,out)
    else: decode(a.capture,sys.stdout)
if __name__=="__main__": main()
