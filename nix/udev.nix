# Reusable NixOS module granting unprivileged active-session access to the
# YUNZII B75 Pro Max VIA HID interface across reconnects.
#
# Uses services.udev.packages (installing lib/udev/rules.d/70-keyglow.rules)
# instead of services.udev.extraRules (which renders as 99-local.rules, too
# late for systemd's 73-seat-late.rules to apply TAG+="uaccess").
{ pkgs, ... }:

let
  keyglowUdevRules = pkgs.runCommand "keyglow-udev-rules" {} ''
    install -Dm644 ${../udev/70-keyglow.rules} "$out/lib/udev/rules.d/70-keyglow.rules"
  '';
in
{
  services.udev.packages = [ keyglowUdevRules ];
}
