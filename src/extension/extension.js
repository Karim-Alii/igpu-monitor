import St from 'gi://St';
import GLib from 'gi://GLib';
import Clutter from 'gi://Clutter';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';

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
            let [success, contents] = GLib.file_get_contents(SHM_PATH);
            if (!success || !contents || contents.length < 32) return;

            let view = new DataView(contents.buffer);
            let render, video, gpuPower, pkgPower;
            let consistent = false;

            // Target 4: Sequence Lock Retry Loop (Atomic Read)
            for (let i = 0; i < 3; i++) {
                let seq1 = view.getUint32(0, true); // Read start sequence

                // If sequence is odd, the C daemon is currently writing
                if (seq1 % 2 !== 0) continue;

                // New Binary Offsets (matching our 56-byte C struct)
                render = view.getUint32(4, true);
                video = view.getUint32(12, true);
                let gpuMW = view.getUint32(16, true);
                let pkgMW = view.getUint32(20, true);

                let seq2 = view.getUint32(0, true); // Read end sequence

                // If sequences match, the data is stable (No Tearing)
                if (seq1 === seq2) {
                    gpuPower = gpuMW / 1000.0;
                    pkgPower = pkgMW / 1000.0;
                    consistent = true;
                    break;
                }
            }

            if (consistent) {
                this._label.set_text(`3D: ${render}% | Video: ${video}% | GPU: ${gpuPower.toFixed(2)}W | Pkg: ${pkgPower.toFixed(2)}W`);
            }
        } catch (e) {
            this._label.set_text('GPU: error');
        }
    }

    disable() {
        if (this._sourceId) GLib.Source.remove(this._sourceId);
        if (this._indicator) this._indicator.destroy();
    }
}