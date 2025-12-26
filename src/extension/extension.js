import St from 'gi://St';
import Clutter from 'gi://Clutter';
import GLib from 'gi://GLib';
import Gio from 'gi://Gio';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import * as PanelMenu from 'resource:///org/gnome/shell/ui/panelMenu.js';
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';

const UPDATE_INTERVAL = 1000; // 1 second
const METRICS_FILE = '/tmp/igpu_monitor.json';

export default class IntelGpuExtension extends Extension {
    enable() {
        this._indicator = new PanelMenu.Button(0.0, this.metadata.name, false);

        this._label = new St.Label({
            text: 'GPU: --% · --W',
            y_align: Clutter.ActorAlign.CENTER,
            style_class: 'panel-button'
        });

        this._indicator.add_child(this._label);
        Main.panel.addToStatusArea(this.uuid, this._indicator);

        this._timeoutId = GLib.timeout_add(GLib.PRIORITY_DEFAULT, UPDATE_INTERVAL, () => {
            this._updateGpuInfo();
            return GLib.SOURCE_CONTINUE;
        });

        this._updateGpuInfo();
    }

    disable() {
        if (this._timeoutId) {
            GLib.Source.remove(this._timeoutId);
            this._timeoutId = null;
        }

        if (this._indicator) {
            this._indicator.destroy();
            this._indicator = null;
            this._label = null;
        }
    }

    _updateGpuInfo() {
        try {
            let file = Gio.File.new_for_path(METRICS_FILE);

            file.load_contents_async(null, (file, res) => {
                try {
                    let [success, contents] = file.load_contents_finish(res);

                    if (success) {
                        let decoder = new TextDecoder('utf-8');
                        let jsonStr = decoder.decode(contents);
                        let data = JSON.parse(jsonStr);

                        let renderBusy = data.engines.Render || 0;
                        let gpuPower = (data.power.GPU || 0).toFixed(1);
                        let pkgPower = (data.power.Package || 0).toFixed(1);

                        this._label.set_text(`GPU: ${renderBusy}% · ${gpuPower}W | CPU: ${pkgPower}W`);
                    }
                } catch (e) {
                    this._label.set_text('GPU: ERR');
                }
            });
        } catch (e) {
            this._label.set_text('GPU: NO DATA');
        }
    }
}
