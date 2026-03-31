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
            // 1. Use Gio for atomic binary read of the SHM file
            let file = Gio.File.new_for_path(SHM_PATH);
            let [success, contents] = file.load_contents(null);

            if (!success || contents.length < 64) {
                this._label.set_text('GPU: waiting...');
                return;
            }

            // GJS Specific: Ensure we wrap the bytes correctly for DataView
            let view = new DataView(contents.buffer, contents.byteOffset, contents.byteLength);
            let render, video, gpuPower, pkgPower;
            let consistent = false;

            // 2. Version Check (Offset 0)
            let daemonVersion = view.getUint32(0, true);
            if (daemonVersion !== 1) {
                this._label.set_text('GPU: ver mismatch');
                return;
            }

            // 3. Seqlock Retry Loop (Offset 4)
            for (let i = 0; i < 3; i++) {
                let seq1 = view.getUint32(4, true);
                if (seq1 % 2 !== 0) continue;

                // Offsets based on telemetry.h: Render(8), Blitter(12), Video(16), GPU(20), PKG(24)
                render   = view.getUint32(8, true);
                video    = view.getUint32(16, true);
                let gpuMW = view.getUint32(20, true);
                let pkgMW = view.getUint32(24, true);

                let seq2 = view.getUint32(4, true);

                if (seq1 === seq2) {
                    gpuPower = gpuMW / 1000.0;
                    pkgPower = pkgMW / 1000.0;
                    consistent = true;
                    break;
                }
            }

            if (consistent) {
                // Safety: Clamp metrics to 100% to fix the "214%" ghost readings
                let r = Math.min(render, 100);
                let v = Math.min(video, 100);
                this._label.set_text(`3D: ${r}% | Video: ${v}% | GPU: ${gpuPower.toFixed(2)}W | Pkg: ${pkgPower.toFixed(2)}W`);
            }
        } catch (e) {
            this._label.set_text('GPU: error');
            // Log the specific error to the system journal for debugging
            console.error(`igpu-monitor error: ${e.message}`);
        }
    }

    disable() {
        if (this._sourceId) GLib.Source.remove(this._sourceId);
        if (this._indicator) this._indicator.destroy();
    }
}