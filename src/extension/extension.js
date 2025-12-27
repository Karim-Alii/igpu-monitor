import St from 'gi://St';
import GLib from 'gi://GLib';
import Clutter from 'gi://Clutter';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';

const DATA_FILE = '/tmp/igpu_monitor.json';

export default class Extension {
    constructor() {
        this._indicator = null;
        this._sourceId = null;
    }

    enable() {
        // Create indicator with label
        this._indicator = new St.BoxLayout({
            style_class: 'panel-button',
            reactive: false
        });

        this._label = new St.Label({
            text: 'GPU: --',
            y_align: Clutter.ActorAlign.CENTER,
            style_class: 'igpu-monitor-label'
        });

        this._indicator.add_child(this._label);

        // Add to LEFT side of the panel
        Main.panel._leftBox.insert_child_at_index(this._indicator, 1);

        // Update every second using GLib instead of Mainloop
        this._sourceId = GLib.timeout_add_seconds(GLib.PRIORITY_DEFAULT, 1, () => {
            this._updateLabel();
            return GLib.SOURCE_CONTINUE;
        });

        this._updateLabel();
    }

    _updateLabel() {
        try {
            let decoder = new TextDecoder('utf-8');
            let [success, contents] = GLib.file_get_contents(DATA_FILE);
            if (!success) {
                this._label.set_text('GPU: --');
                return;
            }

            let data = JSON.parse(decoder.decode(contents));

            // Format: 3D: X% | Video: Y% | GPU: X.XXW | Pkg: Y.YYW
            let render = data.engines.Render || 0;
            let video = data.engines.Video || 0;
            let gpuPower = data.power.GPU || 0.0;
            let pkgPower = data.power.Package || 0.0;

            let text = `3D: ${render}% | Video: ${video}% | GPU: ${gpuPower.toFixed(2)}W | Pkg: ${pkgPower.toFixed(2)}W`;
            this._label.set_text(text);

        } catch (e) {
            this._label.set_text('GPU: error');
            console.error('Intel GPU Monitor error:', e);
        }
    }

    disable() {
        if (this._sourceId) {
            GLib.Source.remove(this._sourceId);
            this._sourceId = null;
        }

        if (this._indicator) {
            this._indicator.destroy();
            this._indicator = null;
        }
    }
}
