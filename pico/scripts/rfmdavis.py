#! /usr/bin/env python3
from random import random


import serial
import time
import datetime
import re
import sys
import requests
from email.utils import parsedate_to_datetime

# for bug compatibility with rtldavis, all our output must go to stderr
sys.stdout=sys.stderr

wantedid = 2

p = None
stats={}
debug=False

def parse_davis(data,matched):
    if (int(matched.group(8)) == wantedid):
       stats['inpackets']=matched.group(3)
       stats['inmissed']=matched.group(4)
       stats['inpct']=matched.group(5)
       stats['rssi'] = matched.group(6)

       t=datetime.datetime.utcnow()
       ourtime = t.strftime("%H:%M:%S.%f")
       print(ourtime,matched.group(2),stats['inpackets'],"0 0 0","msg.ID="+matched.group(8),file=sys.stderr,flush=True)


def main():
   global p
   ports=['/dev/ttyACM0','/dev/ttyACM1','/dev/ttyACM2']
   ser=None

   while (ser is None):
     for port in ports:
        time.sleep(1)
        try:
           ser = serial.Serial(port,baudrate=115200,rtscts=False,dsrdtr=False)  # open serial port
           break
        except Exception as e:
           print(e)
           ser=None
     if (ser is not None):
        break
     print("No port found, waiting")
     time.sleep(10) 


   print(ser.name)
   ser.timeout=5
   # 780661811: 200EB3D4C1AD68DBFF00 250 12 95.42 -56 ok msg.ID=0
   re_raw = re.compile(r"^(\d+):\s+([0-9A-F]+)\s+(\d+)\s+(\d+)\s+([0-9.]+)\s+([-0-9.]+)\s+(\w+)\s+msg.ID=(\d+)",flags=re.I)
   re_bme = re.compile(r"^bme:([-0-9.]+),([-0-9.]+),([-0-9.]+)",flags=re.I)

   while 1:
     try:
        x=ser.readline()
     except (KeyboardInterrupt,SystemExit):
       raise
     except:
       break

     cur_time=time.time()
     if (x is not None):
        datain = x.decode("utf-8").strip()
        if (debug): print("rawin:"+datain)
        matched = re_raw.match(datain)
        if (matched):
           parse_davis(datain,matched)
        matched=re_bme.match(datain)
        if (matched):
      # bme:24.18,101687.32,41.27
           out = {}
           out['extraTemp1']=float(matched.group(1))
           out['extraHumid1']=float(matched.group(2))
           out['pressure']=float(matched.group(3))/100.0
           if ('inpct' in stats):
              out['signal1']=stats['inpct']
           if ('rssi' in stats):
              out['signal2']=stats['rssi']
           outlist=[]
           for k in out.keys():
              if (out[k] is not None):
                 outlist.append(k+"="+str(out[k]))
           if (len(outlist) > 0 ):
              print("extra:"+(','.join(str(x) for x in outlist)),file=sys.stderr,flush=True)
                     

if __name__ == '__main__':
   while(1):
      try:
         main()
      except (KeyboardInterrupt,SystemExit):
         raise
      except:
         raise
      
      if (p is not None):
         p.terminate()
         p.join()
         p=None
         
