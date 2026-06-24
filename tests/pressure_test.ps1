param(
    [int]$Port = 8080,
    [int]$Requests = 2000,
    [int]$Concurrency = 50,
    [int]$Threads = 4,
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..")
$Build = Join-Path $Root "build-windows"
$Exe = Join-Path $Build "$Configuration\reactor_server_windows.exe"
$ResultDir = Join-Path $Root "tests\results"
New-Item -ItemType Directory -Force -Path $ResultDir | Out-Null
$ResultFile = Join-Path $ResultDir ("pressure_windows_{0}.txt" -f (Get-Date -Format "yyyyMMdd_HHmmss"))

cmake -S $Root -B $Build -A x64
cmake --build $Build --config $Configuration

if (-not ("PressureRunner" -as [type])) {
Add-Type -ReferencedAssemblies "System.Net.Http.dll" -TypeDefinition @"
using System;
using System.Collections.Concurrent;
using System.Diagnostics;
using System.Linq;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;

public class PressureResult {
    public int Completed;
    public int Errors;
    public double DurationSeconds;
    public double RequestsPerSecond;
    public double AvgMs;
    public double P50Ms;
    public double P95Ms;
    public double P99Ms;
}

public static class PressureRunner {
    public static PressureResult Run(string target, int requests, int concurrency) {
        int counter = 0;
        var latencies = new ConcurrentBag<double>();
        var errors = new ConcurrentBag<string>();
        var stopwatch = Stopwatch.StartNew();
        Task[] tasks = new Task[concurrency];

        for (int i = 0; i < concurrency; ++i) {
            tasks[i] = Task.Run(async () => {
                using (var client = new HttpClient()) {
                    client.Timeout = TimeSpan.FromSeconds(10);
                    while (true) {
                        int current = Interlocked.Increment(ref counter);
                        if (current > requests) {
                            break;
                        }
                        var one = Stopwatch.StartNew();
                        try {
                            var response = await client.GetAsync(target).ConfigureAwait(false);
                            string body = await response.Content.ReadAsStringAsync().ConfigureAwait(false);
                            if (!response.IsSuccessStatusCode || !body.Contains("hello from")) {
                                errors.Add("bad response " + response.StatusCode);
                            }
                        } catch (Exception ex) {
                            errors.Add(ex.Message);
                        } finally {
                            one.Stop();
                            latencies.Add(one.Elapsed.TotalMilliseconds);
                        }
                    }
                }
            });
        }

        Task.WaitAll(tasks);
        stopwatch.Stop();

        double[] values = latencies.ToArray();
        Array.Sort(values);
        int completed = values.Length;
        Func<double, double> percentile = p => completed == 0 ? 0.0 : values[Math.Min(completed - 1, (int)(completed * p))];
        double avg = completed == 0 ? 0.0 : values.Average();
        return new PressureResult {
            Completed = completed,
            Errors = errors.Count,
            DurationSeconds = stopwatch.Elapsed.TotalSeconds,
            RequestsPerSecond = stopwatch.Elapsed.TotalSeconds > 0 ? completed / stopwatch.Elapsed.TotalSeconds : 0.0,
            AvgMs = avg,
            P50Ms = percentile(0.50),
            P95Ms = percentile(0.95),
            P99Ms = percentile(0.99)
        };
    }
}
"@
}

$log = Join-Path $Build "server-windows.log"
$proc = Start-Process -FilePath $Exe -ArgumentList @("--port", $Port, "--threads", $Threads, "--root", (Join-Path $Root "static")) -NoNewWindow -PassThru -RedirectStandardError $log
try {
    Start-Sleep -Seconds 1
    $target = "http://127.0.0.1:$Port/hello.txt"
    Invoke-WebRequest -UseBasicParsing $target | Out-Null

    $result = [PressureRunner]::Run($target, $Requests, $Concurrency)
    $summary = @"
Pressure test date: $(Get-Date -Format o)
Target: $target
Requests: $Requests
Concurrency: $Concurrency
Completed: $($result.Completed)
Errors: $($result.Errors)
DurationSeconds: $([Math]::Round($result.DurationSeconds, 3))
RequestsPerSecond: $([Math]::Round($result.RequestsPerSecond, 2))
LatencyAvgMs: $([Math]::Round($result.AvgMs, 3))
LatencyP50Ms: $([Math]::Round($result.P50Ms, 3))
LatencyP95Ms: $([Math]::Round($result.P95Ms, 3))
LatencyP99Ms: $([Math]::Round($result.P99Ms, 3))
"@
    $summary | Tee-Object -FilePath $ResultFile
    if ($result.Errors -gt 0) { throw "pressure test completed with $($result.Errors) errors" }
} finally {
    if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force }
}