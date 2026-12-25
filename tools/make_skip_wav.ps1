# Generates res/skip.wav: a short soft two-note "не-а" signal played when
# typo correction skips a Russian word it cannot safely correct.
# 16-bit PCM, mono, 44100 Hz. Not part of the build; run manually on changes.
param(
    [string]$Output = "$PSScriptRoot\..\res\skip.wav"
)

$sampleRate = 44100
$duration = 0.25
$totalSamples = [int]($sampleRate * $duration)

# Two descending notes, short-long, like the spoken "не-а": the first note is
# brief and higher ("не"), the second is longer and lower ("а"). Smooth
# attack/release envelopes avoid clicks and a faint second harmonic softens
# the timbre.
$notes = @(
    @{ start = 0.00; length = 0.075; freq = 783.99; amp = 0.22 }, # G5
    @{ start = 0.105; length = 0.145; freq = 659.25; amp = 0.20 } # E5
)

$samples = New-Object float[] $totalSamples
foreach ($n in $notes) {
    $s0 = [int]($n.start * $sampleRate)
    $count = [int]($n.length * $sampleRate)
    for ($i = 0; $i -lt $count -and ($s0 + $i) -lt $totalSamples; $i++) {
        $t = $i / $sampleRate
        $phase = 2.0 * [Math]::PI * $n.freq * $t
        # Raised-cosine attack then a smooth fade-out.
        $u = $i / [double]$count
        $env = 0.5 * (1.0 - [Math]::Cos(2.0 * [Math]::PI * [Math]::Min($u, 0.5)))
        if ($u -gt 0.35) {
            $v = ($u - 0.35) / 0.65
            $env = 0.5 * (1.0 + [Math]::Cos([Math]::PI * $v))
        }
        $value = [Math]::Sin($phase) + 0.18 * [Math]::Sin(2.0 * $phase)
        $samples[$s0 + $i] += $n.amp * $env * $value
    }
}

$max = 0.0
foreach ($s in $samples) { if ([Math]::Abs($s) -gt $max) { $max = [Math]::Abs($s) } }
$scale = if ($max -gt 0.85) { 0.85 / $max } else { 1.0 }

$stream = [System.IO.File]::Open($Output, [System.IO.FileMode]::Create)
$writer = New-Object System.IO.BinaryWriter($stream)
try {
    $dataBytes = $totalSamples * 2
    $writer.Write([System.Text.Encoding]::ASCII.GetBytes("RIFF"))
    $writer.Write([int](36 + $dataBytes))
    $writer.Write([System.Text.Encoding]::ASCII.GetBytes("WAVE"))
    $writer.Write([System.Text.Encoding]::ASCII.GetBytes("fmt "))
    $writer.Write([int]16)
    $writer.Write([int16]1)           # PCM
    $writer.Write([int16]1)           # mono
    $writer.Write([int]$sampleRate)
    $writer.Write([int]($sampleRate * 2))
    $writer.Write([int16]2)           # block align
    $writer.Write([int16]16)          # bits per sample
    $writer.Write([System.Text.Encoding]::ASCII.GetBytes("data"))
    $writer.Write([int]$dataBytes)
    foreach ($s in $samples) {
        $v = [int][Math]::Round($s * $scale * 32767.0)
        if ($v -gt 32767) { $v = 32767 }
        if ($v -lt -32768) { $v = -32768 }
        $writer.Write([int16]$v)
    }
} finally {
    $writer.Close()
    $stream.Close()
}
