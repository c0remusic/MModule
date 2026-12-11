# MoDule's gate (CLAUDE.md, "Gate"): the build of the gate's targets, then ctest on them, with what a reader needs when it
# goes red. Run it from anywhere:
#   powershell -ExecutionPolicy Bypass -File scripts\windows\gate.ps1 [-Log <file>]
# Green: "GATE GREEN" on the last line and exit 0. Red: "GATE RED", exit 1, each failing test's own output in the log.
#
# - The display is kept awake while it runs: mdDrumsVst3HostTest captures the editor's window, which draws nothing on a
#   display that went to sleep.
# - The machine's load is measured before the tests and written at the top of the log: the tests that time the audio
#   thread against a wall clock (TimingTests below) fail when other programs take the processor (Ableton Live playing,
#   another session's build or survey). Each asks for High priority itself (elektronTimingTest.h: a process does not
#   inherit it from ctest), which takes the preemptions off, not the clock and caches it shares. Such a test that fails
#   is run once more: green on the second run, the gate says so and names the load ("timing test failed under load,
#   passed on its second run"); red twice, the gate is red.
# - Every other test's failure is red at once.
# - A test that skips (exit 77: its firmware, OS or vectors not found) is red too: ctest counts it as passed, and a
#   skipped test proves nothing. The log names each one, and the Syntakt variables the gate could not set; any data
#   missing (the variables above, the flash image, X.20's OS) is red before the build, since a test that skips a part
#   passes.
param(
    [string]$Log = (Join-Path ([System.IO.Path]::GetTempPath()) "module-gate.log"),
    [string]$Build = "temp\cmake_vs22",
    # Lockstep's own build, on JUCE 9 (source/CMakeLists.txt, gearmulator_LOCKSTEP): its tests, the edDrums ones, run
    # there; configured here the first time
    [string]$LockstepBuild = "temp\cmake_lockstep",
    [string]$SyntaktData = "C:\dev\elektron\elektron-work",
    [string]$SyntaktOs = "$env:USERPROFILE\Downloads\Syntakt OS 1.40A\Syntakt OS\Syntakt_OS1.41.syx"
)
$ErrorActionPreference = 'Continue'
$root = Resolve-Path "$PSScriptRoot\..\.."
Set-Location $root

$targets = @(
    "mdAutomationMidiTest", "mdKitDumpFirmwareTest", "mdTrigLatencyFirmwareTest", "mdEngineFirmwareTest",
    "mdDrumsEngineTest", "mdDrumsDeviceTest", "mdDrumsProcessorTest", "mdDrumsSkinTest", "mdDrumsScreensTest",
    "mdDrumsBankTest", "mdDrumsHitPreviewTest", "mdDrumsFirstHitTest", "mdDrumsVst3HostTest", "mdDrumsUpdateTest",
    "mdX20OsTest", "mdX20BuiltinsTest", "mdX20PortTest", "synthLibResamplerTimingTest", "synthLibOutputChannelsTest",
    "mdProtocolKitTest", "stEngineOracleTest", "stVoiceCpuTest", "stMainOracleTest", "stSyntaktTest", "stSyntakt16Test",
    "stSimdTest", "stDrumsFirmwareTest", "stDrumsVst3HostTest", "mdVoicePortTest", "mdVoiceCoefficientsTest", "mdVoiceRomFiltersTest", "stFastBdModernTest", "stFastTablesTest", "stFastSdBasicTest", "stFastResampleTest", "stFastCyAlloyTest", "stFastPcCarbonTest", "stFastSdVintageTest", "stFastCpVintageTest", "stFastSyToyTest", "stFastSyBitsTest", "stFastSpTwinshotTest", "stFastSendFxTest", "stFastLanesTest", "mdFastSendsTest", "mdFastTrackFxTest", "stFastTrackTest", "edDrumsChainTest", "edDrumsEngineTest", "edDrumsLfoTest", "edDrumsHitPreviewTest", "edDrumsHandoffTest", "edDrumsSequencerTest", "edDrumsLocksTest", "edDrumsEditorTest", "edDrumsProcessorTest", "edDrumsNoFlashTest", "edDrumsVst3HostTest", "edDrumsOpenDrumTest", "sophieTest", "edDrumsSampleLibraryTest", "edDrumsSophieTest", "edDrumsAmpTest", "edDrumsTunePitchTest", "edDrumsVintageTest", "edDrumsSyntaktSlotsTest", "edDrumsRateTest", "edDrumsAnalogControlTest", "edDrumsAnalogTest", "edDrumsRytmControlTest", "edDrumsWorstKitCost", "edDrumsCyclesDistTest", "edDrumsAnalogDriveTest", "edDrumsDt2PlayerTest", "edDrumsLayerTest", "edDrumsRytmSoundTest", "edDrumsPushLinkTest", "edDrumsPushCompanionTest", "edDrumsSampleLockTest", "edDrumsDt2StagesTest", "edDrumsDt2FiltersTest", "edDrumsDt2ChorusTest", "edDrumsDt2ReverbTest", "cyFastKickTest", "cyFastSnareMetalTest", "cyFastPercToneTest", "cyFastChordTest")
# The Syntakt's two oracle tests run a second time with the AVX2 kernels off (SYNTAKT_NO_AVX2, set by ctest)
$tests = $targets + @("mdSlideFirmwareTest", "stEngineOracleTestScalar", "stMainOracleTestScalar") |
    Where-Object { $_ -ne "mdTrigLatencyFirmwareTest" }
# Lockstep's targets and tests build and run in its own build, the others in $Build
$isLockstep = { param($_name) $_name -like "edDrums*" }
# Tests that compare the audio thread's wall-clock time with a bound
$timingTests = @("mdDrumsVst3HostTest", "mdDrumsEngineTest", "stDrumsVst3HostTest", "mdFastTrackFxTest", "mdFastSendsTest",
    "stFastSendFxTest", "edDrumsEngineTest", "edDrumsVst3HostTest", "edDrumsRateTest", "edDrumsWorstKitCost", "edDrumsLayerTest",
    "edDrumsVintageTest", "edDrumsSampleLockTest")

$rom = "$env:LOCALAPPDATA\Programs\Gearmulator-Elektron"
$env:GEARMULATOR_MD_FIRMWARE_BIN = "$rom\elektron_sps1-1uw_os1.63.bin"
$env:GEARMULATOR_MM_FIRMWARE_BIN = "$rom\elektron_sfx6-60_os1.32b.bin"
$env:MD_X20_OS = "$rom\Machinedrum_SPS1-UW_OS_X.20_B.syx"
$env:MD_AUTOMATION_REQUIRE_FIRMWARE = "1"

# The Syntakt's tests read the user's OS 1.41 and the original routines' vectors and references, firmware-derived data
# kept outside the repository (CLAUDE.md, "Gate"): each variable left unset is set from $SyntaktData (the .syx from
# $SyntaktOs) where its files are
$joinFiles = { param($_pattern) (Get-ChildItem $_pattern -ErrorAction SilentlyContinue | ForEach-Object FullName) -join ";" }
$syntakt = [ordered]@{
    SYNTAKT_OS_SYX       = $SyntaktOs
    SYNTAKT_SECTION3     = "$SyntaktData\syntakt-1.41\section_3_MAIN_OS.bin"
    SYNTAKT_SECTION7     = "$SyntaktData\syntakt-1.41\section_7_BLOB.bin"
    SYNTAKT_VECTORS      = & $joinFiles "$SyntaktData\vectors\*.stv"
    SYNTAKT_MAIN_VECTORS = & $joinFiles "$SyntaktData\vectors-main\*.stv"
    SYNTAKT_MAIN_OUTPUTS = "$SyntaktData\vectors-main\block_sequence.sto;$SyntaktData\vectors-main\mix_sequence.sto"
    SYNTAKT_SCENARIO     = "$SyntaktData\vectors-main\syntakt_scenario.sto"
    SYNTAKT_REFERENCES   = "$SyntaktData\references"
    SYNTAKT_SAMPLES      = "$SyntaktData\references\twinshot_samples.bin"
    # OPEN DRUM's voices as the original renders them (opendrumRefs, out of the repository)
    OPENDRUM_REFERENCES  = "$SyntaktData\oracle\lxr-eval\references\opendrum.bin"
    # The Syntakt's analog control routines as the original runs them (tools\analog\record.py, out of the repository)
    ANALOG_VECTORS       = "$SyntaktData\vectors-analog"
    # The Rytm's own analog control routines as the original runs them (tools\analog\record_rytm.py, out of the repository)
    RYTM_VECTORS         = "$SyntaktData\vectors-rytm"
    RYTM_SECTION3        = "$SyntaktData\scratch-arch\research\rytm\rytm_174_sec3.bin"
    # The Model:Cycles' VOL+DIST stage as its OS runs it (tools\cycles\vectors_cycles_dist.py, out of the repository)
    CYCLES_DIST_VECTORS  = "$SyntaktData\vectors-cycles-dist"
    # The Model:Cycles' KICK as its OS runs it, and with GATE on (tools\cycles\vectors_cycles*.py, out of the repository)
    CYCLES_VECTORS       = "$SyntaktData\vectors-cycles"
    CYCLES_GATE_VECTORS  = "$SyntaktData\vectors-cycles-gate"
    # Its SNARE and METAL with GATE on and a retrig (cycles-snare-metal\vectors_gate_sm.py, out of the repository)
    CYCLES_GATE_SNARE_VECTORS = "$SyntaktData\vectors-cycles-gate-snare"
    CYCLES_GATE_METAL_VECTORS = "$SyntaktData\vectors-cycles-gate-metal"
    # Its PERC and TONE with GATE on (cycles-perc-tone-chord\vectors_gate_m.py, out of the repository)
    CYCLES_GATE_PERC_VECTORS = "$SyntaktData\vectors-cycles-gate-perc"
    CYCLES_GATE_TONE_VECTORS = "$SyntaktData\vectors-cycles-gate-tone"
    # Its CHORD with GATE on (cycles-perc-tone-chord\vectors_gate_m.py), and the user's OS 1.13 section 3, whose waves
    # CHORD plays (both out of the repository)
    CYCLES_GATE_CHORD_VECTORS = "$SyntaktData\vectors-cycles-gate-chord"
    CYCLES_SECTION3      = "$SyntaktData\model-cycles-1.13\section_3_MAIN_OS.bin"
    # The Digitakt II's sample voice as its OS runs it (tools\dt2\dt2_voice_oracle.py, out of the repository)
    DT2_VECTORS          = "$SyntaktData\vectors-dt2"
    # The Rytm MKII's sample layer as its OS 1.74 runs it, with the sound dumps it played
    # (tools\analog\rytm_layer_vectors.py, out of the repository)
    RYTM_LAYER_VECTORS   = "$SyntaktData\vectors-rytm-layer"
}
$syntaktMissing = @()
foreach($name in $syntakt.Keys)
{
    if([Environment]::GetEnvironmentVariable($name)) { continue }
    $value = $syntakt[$name]
    if($value -and -not ($value -split ";" | Where-Object { -not (Test-Path $_) })) { Set-Item "env:$name" $value }
    else { $syntaktMissing += $name }
}

function Say([string]$_text) { $_text | Tee-Object -FilePath $Log -Append }

# What else uses the processor: other processes' CPU over three seconds, in cores
function Measure-Load
{
    $self = $PID
    $first = @{}
    Get-Process | ForEach-Object { if($_.CPU) { $first[$_.Id] = $_.CPU } }
    Start-Sleep -Seconds 3
    $busy = Get-Process | Where-Object { $_.Id -ne $self -and $first.ContainsKey($_.Id) -and $_.CPU } | ForEach-Object {
        [pscustomobject]@{ Name = $_.Name; Cores = ($_.CPU - $first[$_.Id]) / 3 }
    } | Group-Object Name | ForEach-Object {
        [pscustomobject]@{ Name = $_.Name; Cores = ($_.Group | Measure-Object Cores -Sum).Sum }
    } | Sort-Object Cores -Descending
    $total = ($busy | Measure-Object Cores -Sum).Sum
    $top = ($busy | Select-Object -First 5 | ForEach-Object { "{0} {1:N1}" -f $_.Name, $_.Cores }) -join ", "
    return [pscustomobject]@{ Total = $total; Top = $top }
}

# The display kept on (a display already asleep stays so under these flags: a zero mouse move wakes it first)
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class GateAwake
{
    [DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint esFlags);
    [DllImport("user32.dll")] public static extern void mouse_event(uint dwFlags, int dx, int dy, uint dwData, UIntPtr dwExtraInfo);
}
"@
[GateAwake]::mouse_event(1, 0, 0, 0, [UIntPtr]::Zero)
$continuous = [uint32]2147483648
[GateAwake]::SetThreadExecutionState($continuous -bor [uint32]3) | Out-Null

$green = $false
try
{
    Set-Content -Path $Log -Value ("MoDule gate {0}, {1}" -f (Get-Date -Format "yyyy-MM-dd HH:mm:ss"), (git rev-parse --short HEAD))
    if($syntaktMissing.Count -gt 0) { Say "Syntakt data not found (-SyntaktData, -SyntaktOs): $($syntaktMissing -join ', ')" }
    # Some tests skip a part, not the whole test, without their data (edDrumsSyntaktSlotsTest's comparison with the
    # original, edDrumsSampleLibraryTest's image walked, mdX20OsTest's X.20): they pass, so ctest cannot tell. Data
    # missing is red before anything runs (spec 12, criterion 12: no test of the list skipped, ticket 25)
    $dataMissing = @($syntaktMissing) + @("GEARMULATOR_MD_FIRMWARE_BIN", "MD_X20_OS" |
        Where-Object { $v = [Environment]::GetEnvironmentVariable($_); -not $v -or -not (Test-Path $v) })
    if($dataMissing.Count -gt 0) { throw "the tests' data is missing, which would skip them: $($dataMissing -join ', ')" }
    $start = Get-Date
    # Lockstep's build configured once, with the flags of CLAUDE.md's build and Lockstep's own
    if(-not (Test-Path "$LockstepBuild\CMakeCache.txt"))
    {
        $configured = cmake . -B $LockstepBuild -G "Visual Studio 17 2022" -DBUILD_TESTING=ON `
            -Dgearmulator_LOCKSTEP=ON -Dgearmulator_BUILD_JUCEPLUGIN_AU=OFF -Dgearmulator_BUILD_JUCEPLUGIN_CLAP=OFF `
            -Dgearmulator_BUILD_JUCEPLUGIN_LV2=OFF -Dgearmulator_BUILD_JUCEPLUGIN_Standalone=OFF `
            -Dgearmulator_BUILD_JUCEPLUGIN_VST2=OFF -Dgearmulator_BUILD_FX_PLUGIN=OFF 2>&1
        if($LASTEXITCODE -ne 0)
        {
            $configured | Select-Object -Last 20 | ForEach-Object { Say $_ }
            throw "Lockstep's build could not be configured"
        }
    }
    $trees = @(
        [pscustomobject]@{ Dir = $Build; Targets = @($targets | Where-Object { -not (& $isLockstep $_) });
            Tests = @($tests | Where-Object { -not (& $isLockstep $_) }) },
        [pscustomobject]@{ Dir = $LockstepBuild; Targets = @($targets | Where-Object { & $isLockstep $_ });
            Tests = @($tests | Where-Object { & $isLockstep $_ }) })
    foreach($tree in $trees)
    {
        $built = cmake --build $tree.Dir --config Release -j 6 --target $tree.Targets 2>&1
        $buildExit = $LASTEXITCODE
        $built | Select-String -Pattern "error C|error LNK|: error|error MSB" | Select-Object -First 20 |
            ForEach-Object { Say $_.Line }
        Say "build of $($tree.Dir) exit $buildExit"
        if($buildExit -ne 0) { throw "the build failed" }
    }

    Copy-Item "$rom\*.bin" "$Build\source\elektron\md\mdJucePlugin\Release" -ErrorAction SilentlyContinue
    $load = Measure-Load
    Say ("machine load before the tests: {0:N1} cores besides the gate ({1})" -f $load.Total, $load.Top)
    if($load.Total -gt 1.5)
    {
        Say "WARNING: a busy machine; the timing tests ($($timingTests -join ', ')) may fail on its account"
    }

    $out = @()
    $ctestExit = 0
    foreach($tree in $trees)
    {
        Push-Location $tree.Dir
        $regex = "^(" + ($tree.Tests -join "|") + ")$"
        $treeOut = ctest -C Release -R $regex --output-on-failure 2>&1
        if($LASTEXITCODE -ne 0) { $ctestExit = $LASTEXITCODE }
        $out += $treeOut
        $treeOut | Select-String -Pattern "Test +#|tests passed|tests failed|Total Test time" |
            ForEach-Object { Say $_.Line }
        # The worst kit's cost (edDrumsWorstKitCost), which ctest keeps only in its own log when the test passes
        $last = "Testing\Temporary\LastTest.log"
        $costs = "^(worst kit|dearest chain|  (engines|layer|chain|sends|master|total) )"
        if(Test-Path $last)
        {
            Select-String -Path $last -Pattern $costs | ForEach-Object { Say $_.Line }
        }
        Pop-Location
    }
    $out | Out-File -FilePath "$Log.ctest.txt" -Encoding utf8
    $failed = @($out | Select-String -Pattern "^\s*\d+ - (\S+) \((?!Skipped)" | ForEach-Object { $_.Matches[0].Groups[1].Value })
    # The failing tests' own lines, the ones a reader needs (the whole output is in <log>.ctest.txt)
    if($failed.Count -gt 0)
    {
        Say "---- failing: $($failed -join ', ')"
        $out | Select-String -Pattern "FAIL|stalled|drew nothing|exception|A block of 128" |
            Where-Object { $_.Line -notmatch "tests failed|Test +#" } |
            Select-Object -First 20 | ForEach-Object { Say ("  " + $_.Line.Trim()) }
    }
    Say "ctest exit $ctestExit"
    $skipped = @($out | Select-String -Pattern "Test +#\d+: (\S+) .*\*\*\*Skipped" | ForEach-Object { $_.Matches[0].Groups[1].Value })
    if($skipped.Count -gt 0) { Say "---- skipped, which the gate takes as failed: $($skipped -join ', ')" }

    $red = @($failed | Where-Object { $timingTests -notcontains $_ }) + $skipped
    $retry = @($failed | Where-Object { $timingTests -contains $_ })
    if($ctestExit -eq 0 -and $skipped.Count -eq 0)
    {
        $green = $true
    }
    elseif($red.Count -eq 0 -and $retry.Count -gt 0)
    {
        # Only timing tests failed: once more, each in its own build, with the load measured again
        $load2 = Measure-Load
        Say ("second run of {0}, machine load {1:N1} cores ({2})" -f ($retry -join ", "), $load2.Total, $load2.Top)
        $againGreen = $true
        foreach($tree in $trees)
        {
            $mine = @($retry | Where-Object { $tree.Tests -contains $_ })
            if($mine.Count -eq 0) { continue }
            Push-Location $tree.Dir
            $again = ctest -C Release -R ("^(" + ($mine -join "|") + ")$") --output-on-failure 2>&1
            if($LASTEXITCODE -ne 0) { $againGreen = $false }
            Pop-Location
            $again | Out-File -FilePath "$Log.ctest-rerun.txt" -Encoding utf8 -Append
            $again | Select-String -Pattern "Test +#|tests passed|stalled|FAIL" | ForEach-Object { Say $_.Line }
        }
        if($againGreen)
        {
            Say "timing test failed under load, passed on its second run: $($retry -join ', ')"
            $green = $true
        }
    }
    Say ("elapsed {0:N0} s" -f ((Get-Date) - $start).TotalSeconds)
}
catch
{
    Say "stopped: $_"
}
finally
{
    [GateAwake]::SetThreadExecutionState($continuous) | Out-Null
    Say $(if($green) { "GATE GREEN" } else { "GATE RED" })
}
exit $(if($green) { 0 } else { 1 })
