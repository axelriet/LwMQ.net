# TransportSwitch

This sample creates a raw n:m channel and test peers. The channel forwards
complete buffers between its transports. The peers verify the received data.

## Run a network switch service

`lwmq-switch.exe` hosts a switch in a separate process. The runtime and SDK
installers place the executable and `LmqSwitch.md` in
`%SystemRoot%\System32\LwMQ`.

The following example saves a one-ingress, one-egress topology, creates its
SCM service, and starts it. Run the commands in elevated **PowerShell 7.3 or
later**. Saving the topology writes protected HKLM settings; creating the
service requires SCM configuration access. Use **Run as administrator**.

```powershell
$PSNativeCommandArgumentPassing = 'Standard'
$Switch = Join-Path $env:SystemRoot 'System32\LwMQ\lwmq-switch.exe'
$Name = 'LmqSwitch'

& $Switch -service $Name -in 'npipe://WorkInput' -out 'npipe://WorkerOutput' -buffer-size 4096 -buffer-count 8
if ($LASTEXITCODE -ne 0) { throw 'Switch configuration failed.' }

$ImagePath = '"{0}" -service "{1}"' -f $Switch, $Name
sc.exe create $Name type= own start= demand displayName= 'LwMQ Network Switch Service' binPath= $ImagePath
if ($LASTEXITCODE -ne 0) { throw 'Service creation failed.' }

sc.exe start $Name
if ($LASTEXITCODE -ne 0) { throw 'Service startup failed.' }
```

Services and msconfig show **LwMQ Network Switch Service**. `sc.exe query`
uses the SCM name, **LmqSwitch**. The executable's `-service` argument must
match that SCM name. Give each additional instance a distinct SCM name,
display name, and endpoint set.

The switch listens on `npipe://WorkInput` and connects to
`npipe://WorkerOutput`. A sending application connects to the ingress; a
receiving application listens on the egress endpoint. Both peers use 4096-byte
buffers. Each configured switch transport has eight buffers for its enabled
direction.

The saved ports and buffer settings are under
`HKLM\Software\ARSD\LwMQ\LmqSwitch\LmqSwitch`. Stop the service before
saving a replacement configuration, then start it to load the new settings.
Use its service identity's endpoint permissions; this example uses the
LocalSystem default selected by `sc.exe create`.

Inspect or stop the service from an account with the corresponding SCM rights:

```powershell
sc.exe query LmqSwitch
sc.exe stop LmqSwitch
```

When retiring this deployment, stop the service and remove its SCM entry:

```powershell
sc.exe delete LmqSwitch
```

See the installed guide or the
[network switch guide](https://www.lwmq.net/guide/lmqswitch.html) for TCP,
HvSocket, duplex, and multi-instance topologies.
