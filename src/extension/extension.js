import St from 'gi://St';
import GLib from 'gi://GLib';
import Clutter from 'gi://Clutter';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import Gio from 'gi://Gio'; // Added Gio for robust binary I/O

const SHM_PATH = '/dev/shm/igpu_telemetry';

export default class Extension {
    constructor() {
        this._indicator = null;
        this._sourceId = null;
    }

    enable() {
        this._indicator = new St.BoxLayout({ style_class: 'panel-button', reactive: false });
        this._label = new St.Label({
            text: 'GPU: ...',
            y_align: Clutter.ActorAlign.CENTER,
            style_class: 'igpu-monitor-label'
        });
        this._indicator.add_child(this._label);
        Main.panel._leftBox.insert_child_at_index(this._indicator, 1);

        this._sourceId = GLib.timeout_add_seconds(GLib.PRIORITY_DEFAULT, 1, () => {
            this._updateLabel();
            return GLib.SOURCE_CONTINUE;
        });
        this._updateLabel();
    }

    _updateLabel() {
        try {
            // FIXED: Changed SH_PATH to SHM_PATH to match the constant above
            let file = Gio.File.new_for_path(SHM_PATH);
            let [success, contents] = file.load_contents(null);

            if (!success || contents.length < 64) {
                this._label.set_text('GPU: waiting...');
                return;
            }

            let view = new DataView(contents.buffer, contents.byteOffset, contents.byteLength);
            let render, video, gpuMhz, cpuMhz, gpuPower, pkgPower;
            let consistent = false;

            // 1. Version Guard: Checking for Version 3
            let daemonVersion = view.getUint32(0, true);
            if (daemonVersion !== 3) {
                this._label.set_text(`GPU: ver mismatch (${daemonVersion})`);
                return;
            }

            // 2. Atomic Read Loop (Sequence Lock)
            for (let i = 0; i < 3; i++) {
                let seq1 = view.getUint32(4, true); // sequence at Offset 4
                if (seq1 % 2 !== 0) continue;

                // 3. Offset Mapping for Version 3
                render   = view.getUint32(8, true);
                video    = view.getUint32(16, true);
                gpuMhz   = view.getUint32(20, true);
                cpuMhz   = view.getUint32(24, true);
                let gpuMW = view.getUint32(28, true);
                let pkgMW = view.getUint32(32, true);

                let seq2 = view.getUint32(4, true);

                if (seq1 === seq2) {
                    gpuPower = gpuMW / 1000.0;
                    pkgPower = pkgMW / 1000.0;
                    consistent = true;
                    break;
                }
            }

            if (consistent) {
                let r = Math.min(render, 100);
                let v = Math.min(video, 100);

                // Final requested format including Frequencies
                this._label.set_text(
                    `3D: ${r}% | Video: ${v}% | GPU: ${gpuPower.toFixed(2)}W | ` +
                    `Pkg: ${pkgPower.toFixed(2)}W | CPU: ${cpuMhz} MHz | GPU: ${gpuMhz} MHz`
                );
            }
        } catch (e) {
            this._label.set_text('GPU: error');
            // Using log() for standard GNOME extension debugging
            log(`igpu-monitor error: ${e.message}`);
        }
    }

    disable() {
        if (this._sourceId) GLib.Source.remove(this._sourceId);
        if (this._indicator) this._indicator.destroy();
    }
}