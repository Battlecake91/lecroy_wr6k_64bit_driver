# Automatischer Build/Test-Install

`scripts\build-test-install.ps1` automatisiert den aktuellen x64-Bring-up-Zyklus:

1. `LecS65AcqDrv.sys` bauen
2. `lecdiag.exe` bauen
3. Testzertifikat erzeugen oder wiederverwenden
4. SYS signieren
5. CAT nach dem SYS-Signing neu erzeugen
6. CAT signieren und beide Signaturen prüfen
7. prüfen, ob das neue Paket neuer ist als das gebundene `oem*.inf` fuer `PCI\VEN_1570&DEV_0005`
8. das neue Paket installieren und die installierte Datei mit dem Paket vergleichen
9. PnP-Status prüfen
10. optional den sicheren `lecdiag bars`-Dump ausführen

Aus einer PowerShell als Administrator:

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\scripts\build-test-install.ps1 -RunBars
```

Nützliche Optionen:

```powershell
# Nur bauen/signieren, installierten Treiber nicht anfassen
.\scripts\build-test-install.ps1 -SkipInstall

# Vorhandenen Build neu paketieren/installieren
.\scripts\build-test-install.ps1 -SkipBuild -RunBars

# Paket mit höherer Version, wenn schon ein gleich altes oder neueres installiert ist
.\scripts\build-test-install.ps1 -DriverVersion 0.2027.101.1

# Release-Build
.\scripts\build-test-install.ps1 -Configuration Release
```

Das Skript löscht kein Treiberpaket. Das bisherige bleibt als Rückweg im Driver Store. Den
Befehl für den Rückweg gibt das Skript am Ende aus. Ist das neue Paket nicht neuer als das
gebundene, bricht es vor der Installation ab.

Ein Build mit diesem Skript lässt DMA gesperrt, XStream kann damit nicht messen. Für einen
funktionsfähigen Build ist `/p:LecDmaNormalRetirement=1` nötig.

Das Skript führt bewusst keine rohen BAR-Reads oder BAR-Writes aus.