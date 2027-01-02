' XStream end-to-end checks in VBScript, the scripting language XStream documents.
'
' PowerShell cannot resolve child objects of the XStream automation model
' (Item() returns null or E_FAIL), so test-xstream-e2e.ps1 never gets past its
' readiness check. This script covers the same checks and adds freshness.
'
' Usage, in the interactive session that runs XStream:
'   cscript //Nologo test-xstream-native.vbs [/out:file] [/probe:name]
'       [/vpp:volts] [/hz:frequency] [/deep:samples] [/live:seconds] [/all4]
'       [/roll:seconds]
' Every setting changed here is restored at the end. Exit code 1 means a failure.
Option Explicit
Dim app, acq, hor, c1, outFile, passed, failed, skipped, lastSum
Dim v0, o0, h0, m0, t0, cp0, bw0, er0, streak
passed = 0 : failed = 0 : skipped = 0 : lastSum = ""
Set outFile = Nothing
If WScript.Arguments.Named.Exists("out") Then Set outFile = CreateObject("Scripting.FileSystemObject").CreateTextFile(WScript.Arguments.Named("out"), True)

Sub Say(s)
  If outFile Is Nothing Then WScript.Echo s Else outFile.WriteLine s
End Sub
Sub Result(ok, name, detail)
  If ok Then passed = passed + 1 : Say "[PASS] " & name & ": " & detail Else failed = failed + 1 : Say "[FAIL] " & name & ": " & detail
End Sub
Sub Skip(name, why)
  skipped = skipped + 1 : Say "[SKIP] " & name & ": " & why
End Sub
Function Named(key, def)
  Named = def : If WScript.Arguments.Named.Exists(key) Then Named = WScript.Arguments.Named(key)
End Function
Function Number(s)
  Number = CDbl(Replace(s, ".", Mid(CStr(1.5), 2, 1)))
End Function

' One forced acquisition. True only if the channel delivers new, numeric data.
Function Fresh(channel, detail)
  Dim ok, r, n, a, i, st, sum, bad, lo, hi
  Fresh = False
  On Error Resume Next
  ok = acq.Acquire(2 + 12 * hor.HorScale.Value, True)
  If Err.Number <> 0 Then detail = "Acquire error " & Err.Description : Exit Function
  Fresh = Changed(channel, detail) And CBool(ok)
  detail = "acquire=" & ok & " " & detail
End Function
Function Changed(channel, detail)
  Dim r, n, a, i, st, sum, bad, lo, hi
  Changed = False
  On Error Resume Next
  Set r = channel.Out.Result : n = r.Samples
  If Err.Number <> 0 Then detail = "no result " & Err.Description : Exit Function
  If n < 1 Then detail = "no samples" : Exit Function
  st = Int(n / 10000) : If st < 1 Then st = 1
  a = r.DataArray(True, Int(n / st), 0, st)
  If Err.Number <> 0 Then detail = "data error " & Err.Description : Exit Function
  lo = a(0) : hi = a(0) : sum = 0 : bad = 0
  For i = 0 To UBound(a)
    If Not IsNumeric(a(i)) Then bad = bad + 1
    If a(i) < lo Then lo = a(i)
    If a(i) > hi Then hi = a(i)
    sum = sum + ((i Mod 977) + 1) * a(i)
  Next
  detail = "samples=" & n & " checked=" & (UBound(a) + 1) & " min=" & FormatNumber(lo, 4) & " max=" & FormatNumber(hi, 4) & " nonnumeric=" & bad & " new=" & (CStr(sum) <> lastSum)
  Changed = (bad = 0) And (CStr(sum) <> lastSum)
  lastSum = CStr(sum)
End Function

' Compares every rising edge of a periodic signal with an even grid. A lost, repeated
' or swapped block of samples moves the edges or changes their number.
Function NoGaps(channel, hz, stride, detail)
  Dim r, n, a, i, p, x, prev, lo, hi, m, h, state, pos, e, cnt, ed(), k, per, dev, worst, want
  NoGaps = False
  On Error Resume Next
  Set r = channel.Out.Result : n = r.Samples : want = n * r.HorizontalPerStep * hz
  If Err.Number <> 0 Or want < 20 Then detail = "no usable record, samples=" & n & " " & Err.Description : Exit Function
  ReDim ed(CLng(want * 3) + 10)
  a = r.DataArray(True, 10000, 0, Int(n / 10000)) : lo = a(0) : hi = a(0)
  For i = 0 To UBound(a)
    If a(i) < lo Then lo = a(i)
    If a(i) > hi Then hi = a(i)
  Next
  If Err.Number <> 0 Then detail = "data error " & Err.Description : Exit Function
  m = (lo + hi) / 2 : h = (hi - lo) * 0.15 : state = 2 : prev = m : pos = 0
  For p = 0 To n - 1 Step 100000 * stride
    cnt = 100000 : If p + cnt * stride > n Then cnt = Int((n - p) / stride)
    If cnt > 0 Then
      a = r.DataArray(True, cnt, p, stride)
      For i = 0 To UBound(a)
        x = a(i)
        If state = 1 Then
          If x < m - h Then state = 0
        Else
          If x > m And prev <= m Then pos = p + (i - (x - m) / (x - prev)) * stride
          If x > m + h Then
            If state = 0 And e <= UBound(ed) Then ed(e) = pos : e = e + 1
            state = 1
          End If
        End If
        prev = x
      Next
    End If
  Next
  If Err.Number <> 0 Or e < 3 Then detail = "edges=" & e & " expected=" & FormatNumber(want, 1) & " " & Err.Description : Exit Function
  per = (ed(e - 1) - ed(0)) / (e - 1)
  For k = 0 To e - 1
    dev = Abs(ed(k) - ed(0) - k * per) : If dev > worst Then worst = dev
  Next
  detail = "samples=" & n & " edges=" & e & " expected=" & FormatNumber(want, 1) & " deviation=" & FormatNumber(100 * worst / per, 3) & "% of a period"
  NoGaps = Abs(e - want) <= 1.5 And worst <= 0.02 * per + 2
End Function

Sub RoundTrip(name, control, candidate, numeric)
  Dim old, back, ok, d
  old = control.Value
  On Error Resume Next
  control.Value = candidate
  back = control.Value
  If numeric Then ok = Abs(back - candidate) <= 0.35 * Abs(candidate) Else ok = (LCase(CStr(back)) = LCase(CStr(candidate)))
  If Err.Number <> 0 Then d = Err.Description : ok = False : Err.Clear
  On Error Goto 0
  If ok Then ok = Fresh(c1, d)
  control.Value = old
  Result ok And (CStr(control.Value) = CStr(old)), name, old & " -> " & back & " -> " & control.Value & " " & d
End Sub

Dim d, ok, d2, i, ch, t, n, good, views(4)
Set app = CreateObject("LeCroy.XStreamDSO")
Set acq = app.Acquisition : Set hor = app.Acquisition.Horizontal : Set c1 = app.Acquisition.C1
Result True, "XStream COM connection", app.InstrumentModel & " " & app.FirmwareVersion
v0 = c1.VerScale.Value : o0 = c1.VerOffset.Value : h0 = hor.HorScale.Value : m0 = hor.MaxSamples.Value : t0 = acq.TriggerMode.Value
Result v0 > 0 And h0 > 0, "Read scales", "VerScale=" & v0 & " VerOffset=" & o0 & " HorScale=" & h0 & " MaxSamples=" & m0 & " TriggerMode=" & t0
acq.TriggerMode.Value = "Stopped" : c1.VerOffset.Value = 0
If hor.HorScale.Value > 0.01 Then hor.HorScale.Value = 0.00001

ok = Fresh(c1, d) : Result ok, "Forced acquisition delivers numeric C1 data", d
ok = Fresh(c1, d) : Result ok, "Second acquisition delivers new C1 data", d
RoundTrip "C1 vertical scale", c1.VerScale, c1.VerScale.Value * 2, True
RoundTrip "Horizontal scale", hor.HorScale, hor.HorScale.Value * 2, True
If UCase(c1.Coupling.Value) = "AC1M" Then d = "DC1M" Else d = "AC1M"
RoundTrip "C1 coupling", c1.Coupling, d, False
If LCase(c1.BandwidthLimit.Value) = "full" Then d = "20MHz" Else d = "Full"
RoundTrip "C1 bandwidth limit", c1.BandwidthLimit, d, False

If WScript.Arguments.Named.Exists("probe") Then
  Result InStr(1, c1.ProbeName.Value, Named("probe", ""), 1) > 0, "C1 probe identity", c1.ProbeName.Value
Else
  Skip "C1 probe identity", "no /probe value"
End If

' Vertical range for a signal of /vpp volts that starts at or is centered on 0 V.
Sub ShowSignal
  If WScript.Arguments.Named.Exists("vpp") Then c1.VerScale.Value = Number(Named("vpp", "1")) / 3.5 : c1.VerOffset.Value = 0
End Sub
' Shows about ten periods, with the vertical range set for /vpp, before measuring.
' Without a signal XStream returns no number: that is a failure, and the settings
' are restored all the same.
Sub Measure(name, engine, key)
  Dim p, e0, s0, w0, value, want, ok
  If Not WScript.Arguments.Named.Exists(key) Then Skip name, "no /" & key & " value" : Exit Sub
  Set p = app.Measure.P1 : e0 = p.ParamEngine.Value : s0 = p.Source1.Value : w0 = p.View.Value : want = Number(Named(key, "0"))
  On Error Resume Next
  If WScript.Arguments.Named.Exists("hz") Then hor.HorScale.Value = 1 / Number(Named("hz", "1000"))
  ShowSignal
  p.View.Value = True : p.ParamEngine.Value = engine : p.Source1.Value = "C1"
  acq.Acquire 2, True
  value = "no value" : value = p.Out.Result.Value : Err.Clear
  p.ParamEngine.Value = e0 : p.Source1.Value = s0 : p.View.Value = w0
  hor.HorScale.Value = h0 : c1.VerScale.Value = v0 : c1.VerOffset.Value = o0
  On Error Goto 0
  ok = IsNumeric(value) : If ok Then ok = Abs(CDbl(value) - want) <= 0.15 * Abs(want)
  Result ok, name, value & " expected " & want
End Sub
Measure "C1 amplitude", "AMPL", "vpp"
Measure "C1 frequency", "FREQ", "hz"

If WScript.Arguments.Named.Exists("deep") Then
  hor.MaxSamples.Value = Number(Named("deep", "5000000")) : hor.HorScale.Value = 0.0005
  For i = 1 To 3 : ok = Fresh(c1, d) : Result ok, "Deep acquisition " & i, d : Next
  If WScript.Arguments.Named.Exists("all4") Then
    For i = 1 To 4 : views(i) = Eval("acq.C" & i & ".View.Value") : Execute "acq.C" & i & ".View.Value = True" : Next
    acq.Acquire 2, True
    ok = Fresh(c1, d) : d = "C1 " & d
    For i = 2 To 4 : Execute "Set ch = acq.C" & i : ok = Changed(ch, d2) And ok : d = d & " | C" & i & " " & d2 : Next
    Result ok, "Deep acquisition on four channels", d
    For i = 1 To 4 : Execute "acq.C" & i & ".View.Value = views(i)" : Next
  End If
  If WScript.Arguments.Named.Exists("hz") Then
    ShowSignal : hor.HorScale.Value = 20 / Number(Named("hz", "1000"))
    acq.Acquire 2 + 12 * hor.HorScale.Value, True
    ok = NoGaps(c1, Number(Named("hz", "1000")), 10, d) : Result ok, "Deep record has no gaps", d
    c1.VerScale.Value = v0 : c1.VerOffset.Value = o0
  End If
  hor.MaxSamples.Value = m0 : hor.HorScale.Value = h0
End If

If WScript.Arguments.Named.Exists("live") Then
  If hor.HorScale.Value > 0.01 Then hor.HorScale.Value = 0.00001
  hor.MaxSamples.Value = 1000000
  ' About two minutes after its start XStream calibrates itself and shows no new data
  ' for about four seconds. Report such a pause, but fail if the updates do not resume.
  acq.TriggerMode.Value = "Auto" : t = Timer : n = 0 : good = 0 : streak = 0
  Do While Timer - t < CInt(Named("live", "8")) Or (good < n And streak < 5 And Timer - t < CInt(Named("live", "8")) + 12)
    WScript.Sleep 700 : n = n + 1
    If Changed(c1, d) Then
      good = good + 1 : streak = streak + 1
    Else
      streak = 0
    End If
  Loop
  d = d & " at " & hor.HorScale.Value & " s/div " & c1.VerScale.Value & " V/div MaxSamples=" & hor.MaxSamples.Value & " " & acq.TriggerMode.Value
  acq.TriggerMode.Value = "Stopped" : hor.MaxSamples.Value = m0
  Result n > 0 And (good = n Or (streak >= 5 And n - good <= 12)), "Live acquisition keeps updating", good & " of " & n & " looks had new data, the last " & streak & " in a row, last " & d
End If

' Roll mode uses CFDC2110 0x91 and 0xA0. If the driver rejects them, XStream stops
' acquiring, also at fast timebases, until it is restarted.
If WScript.Arguments.Named.Exists("roll") Then
  acq.TriggerMode.Value = "Stopped" : hor.MaxSamples.Value = m0 : hor.HorScale.Value = 1
  Result LCase(hor.SampleMode.Value) = "roll", "Roll mode is selected at 1 s/div", hor.SampleMode.Value & " " & hor.SamplingRate.Value & " S/s"
  acq.TriggerMode.Value = "Auto" : WScript.Sleep 3000
  t = Timer : n = 0 : good = 0 : ok = Changed(c1, d)
  Do While Timer - t < CInt(Named("roll", "10"))
    WScript.Sleep 1000 : n = n + 1 : If Changed(c1, d) Then good = good + 1
  Loop
  Result n > 0 And good = n And acq.TriggerMode.Value = "Auto", "Roll trace keeps moving", good & " of " & n & " looks had new data, last " & d
  acq.TriggerMode.Value = "Stopped"
  If WScript.Arguments.Named.Exists("hz") Then
    ' The enhanced-resolution filter flattens the signal at roll-mode sample rates.
    er0 = c1.EnhanceResType.Value : c1.EnhanceResType.Value = "None" : ShowSignal
    hor.HorScale.Value = 0.2 : acq.TriggerMode.Value = "Auto" : WScript.Sleep 4500
    acq.TriggerMode.Value = "Stopped" : WScript.Sleep 700
    ok = NoGaps(c1, Number(Named("hz", "1000")), 1, d) : Result ok, "Roll record has no gaps", hor.SampleMode.Value & " " & d
    c1.EnhanceResType.Value = er0 : c1.VerScale.Value = v0 : c1.VerOffset.Value = o0
  End If
  hor.HorScale.Value = 0.00001
  ok = Fresh(c1, d) : Result ok, "Fast acquisition works after roll mode", hor.SampleMode.Value & " " & d
End If

c1.VerScale.Value = v0 : c1.VerOffset.Value = o0 : hor.HorScale.Value = h0 : hor.MaxSamples.Value = m0 : acq.TriggerMode.Value = t0
Result c1.VerScale.Value = v0 And hor.HorScale.Value = h0 And hor.MaxSamples.Value = m0 And acq.TriggerMode.Value = t0, "Settings restored", "HorScale=" & hor.HorScale.Value & " MaxSamples=" & hor.MaxSamples.Value & " TriggerMode=" & acq.TriggerMode.Value
Say "RESULT passed=" & passed & " failed=" & failed & " skipped=" & skipped
If failed > 0 Then WScript.Quit 1
