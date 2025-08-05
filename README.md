# Libuv Server

The server demonstrates how single-threaded processing blocks subsequent
requests until the current one completes, showing the fundamental limitation
that leads to the need for multi-threading or async processing in real servers.

```
gcc -o main main.c -luv && ./main
```

**Single-Thread Simulation:**
- Global `processing_request` flag blocks concurrent requests
- Returns 503 "Server Busy" when already processing
- Shows detailed processing stages with timestamps

**Processing Stages:**
1. Authentication (50ms)
2. Database query (100ms) 
3. Business logic (75ms)
4. Response generation and sending

**New Endpoints:**
- `/` - Normal processing (~225ms)
- `/api` - JSON API endpoint
- `/slow` - Extra slow endpoint (+500ms)

**Logging Output:**
- Request ID tracking
- Processing stage timestamps
- Thread availability status
- Total processing time

**Testing Concurrent Requests:**
```bash
# Send multiple requests to see blocking
curl http://localhost:7000/ & curl http://localhost:7000/api &

# Test slow endpoint
curl http://localhost:7000/slow
```


### AB results (bad needs review/refinement)
```
ab -n 1000 -c 20 http://ubuntu-24.orb.local:7000/api
This is ApacheBench, Version 2.3 <$Revision: 1913912 $>
Copyright 1996 Adam Twiss, Zeus Technology Ltd, http://www.zeustech.net/
Licensed to The Apache Software Foundation, http://www.apache.org/

Benchmarking ubuntu-24.orb.local (be patient)
Completed 100 requests
Completed 200 requests
Completed 300 requests
Completed 400 requests
Completed 500 requests
Completed 600 requests
Completed 700 requests
Completed 800 requests
Completed 900 requests
Completed 1000 requests
Finished 1000 requests


Server Software:        libuv-threaded/1.0
Server Hostname:        ubuntu-24.orb.local
Server Port:            7000

Document Path:          /api
Document Length:        124 bytes

Concurrency Level:      20
Time taken for tests:   115.242 seconds
Complete requests:      1000
Failed requests:        991
   (Connect: 0, Receive: 0, Length: 991, Exceptions: 0)
Total transferred:      282884 bytes
HTML transferred:       126884 bytes
Requests per second:    8.68 [#/sec] (mean)
Time per request:       2304.840 [ms] (mean)
Time per request:       115.242 [ms] (mean, across all concurrent requests)
Transfer rate:          2.40 [Kbytes/sec] received

Connection Times (ms)
              min  mean[+/-sd] median   max
Connect:        0    1   0.4      0       4
Processing:   461 2274 167.8   2294    2323
Waiting:      461 2274 167.8   2294    2323
Total:        463 2275 167.6   2295    2324
ERROR: The median and mean for the initial connection time are more than twice the standard
       deviation apart. These results are NOT reliable.

Percentage of the requests served within a certain time (ms)
  50%   2295
  66%   2297
  75%   2299
  80%   2300
  90%   2303
  95%   2306
  98%   2310
  99%   2315
 100%   2324 (longest request)
```

