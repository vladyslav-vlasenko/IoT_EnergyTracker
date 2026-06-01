## Short API description
### Connection to ESP Soft AP (Access Point)
This part is created for remote connection to client's WiFi and acquiring some extended logs. It leverages ESP as a server to acquire credentials.
**** 
- `http://esp_ap_ip_address/connection` - connecting to uri responsible for connection process.
- `scan` - scanning net for presence of different APs.
- `connect [num]:[password]` - choose network which has an order number `[num]` and passing there a password `[password]` relevant to this network (all is typed without square brackets `[]`).
****
- `http://esp_ap_ip_address/logs` - connecting to uri responsible for transfering logs to ESP server's client.
- `start` - send all logs that are already stored in internal ESP logs buffer and also present instant logs.
****
### Logs designations
##### Logs related to network
- `n01/` - *ESP WiFi station interface launched*
- `n02/` - *ESP WiFi Soft-AP interface launched*
- `n03/` - *ESP HTTP server launched*
- `n04/` - *Websocket logs session launched*
- `n05/` - *Websocket connection session closed*
- `n06/` - *Websocket logs session closed*
##### Logs related to Photoresistor detaction events
- `l01/` - *LED is ON*
- `l02/` - *LED is OFF*
