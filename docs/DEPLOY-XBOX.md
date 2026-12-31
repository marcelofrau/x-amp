# Deploy X-Amp to Xbox Developer Mode

On the Xbox, open **Dev Home > Remote Access** and enable Xbox Device Portal. The PC must be able to reach the address shown there.

## PowerShell

Use PowerShell 7 and `curl.exe`. Copy `.env.example` to `.env` and set `XBOX_IP`, `XBOX_USER` and `XBOX_PASS` to the Remote Access settings. Only set `XBOX_PORT` if your portal uses a port other than `11443`. `.env` is ignored by Git. To reuse another project's settings without copying them, pass `-EnvFile <path>`.

```powershell
# Build and sign a Release package, then install it
pwsh ./scripts/deploy-xbox.ps1 -Build -SkipCertificateCheck

# Install a Release package already built by scripts/package.ps1
pwsh ./scripts/deploy-xbox.ps1 -SkipCertificateCheck
```

`-SkipCertificateCheck` is for the default self-signed HTTPS certificate on your own console. Omit it if the Device Portal certificate is already trusted. Use `-Configuration Debug` to select the Debug package.

## Browser

Run `pwsh ./scripts/package.ps1`, then open `https://<xbox-ip>:11443`. In Dev Home's **My games & apps**, choose **Add**, select the `.msix` from `AppPackages/Release/`, and add the framework files from the package's `Dependencies/x64` folder. The same files are in the ZIP under `AppPackages/`.

## Verify on the console

Open X-Amp from its Dev Home tile. The startup screen shows **X-AMP** and **Hello, world!**. For startup diagnostics, use Device Portal's file explorer to find `LocalAppData/<X-Amp package family>/LocalState/logs/xamp.log`. A successful first frame logs `presented Hello, world!`.

## Visual Studio

Run `pwsh ./scripts/open-vs.ps1`, select **X-Amp** and **Debug | x64**, then open the project's **Debugging** properties. Set the debugger to **Remote Machine**, enter the console address and select **Universal (Unencrypted Protocol)**. Use F5 and pair using the PIN shown on the console if prompted. This path is separate from signed MSIX installation through Device Portal.
