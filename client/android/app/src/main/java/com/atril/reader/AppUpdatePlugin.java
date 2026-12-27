package com.atril.reader;

import com.getcapacitor.Plugin;
import com.getcapacitor.PluginCall;
import com.getcapacitor.PluginMethod;
import com.getcapacitor.annotation.CapacitorPlugin;

/** Lets the page ask for the update card (UpdateCard, the same in all of Juanma's apps) in the theme it is wearing. */
@CapacitorPlugin(name = "AppUpdate")
public class AppUpdatePlugin extends Plugin {
    @PluginMethod
    public void check(PluginCall call) {
        UpdateCard.Look look = Boolean.TRUE.equals(call.getBoolean("dark")) ? UpdateCard.Look.DARK : UpdateCard.Look.LIGHT;
        boolean manual = Boolean.TRUE.equals(call.getBoolean("manual"));
        getActivity().runOnUiThread(() -> {
            if (manual) UpdateCard.checkNow(getActivity(), look);
            else UpdateCard.check(getActivity(), look);
        });
        call.resolve();
    }
}
