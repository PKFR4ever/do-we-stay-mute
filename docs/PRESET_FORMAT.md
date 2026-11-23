# Local preset JSON v1

This is a portable **local planning format**. Import and export validate structure and preserve typed values. A valid file does not imply that Ampero One can accept its model IDs or raw values. Device writes require a separately verified, firmware-matched capability registry and write/read-back support.

```json
{
  "schema_version": 1,
  "id": "local-1",
  "name": "quiet test",
  "engine_id": "local-plan",
  "firmware_version": "V1.2",
  "modules": [
    {
      "slot_id": "AMP",
      "model_id": "unmapped",
      "enabled": true,
      "parameters": {
        "gain": { "type": "integer", "raw": "50" },
        "mix": { "type": "float", "raw": 0.5 },
        "bright": { "type": "boolean", "raw": false }
      }
    }
  ],
  "tags": ["draft"],
  "notes": "Manual tone plan; no hardware mapping."
}
```

The integer `raw` field is a decimal string so all signed 64-bit values round-trip exactly. Floating values must be finite. Import rejects missing or mistyped required fields, unsupported schema versions, duplicate module slots, empty IDs or names, and non-finite values. The local format keeps module order; device legality is checked separately against `EngineCapabilities` for the exact engine and firmware.

The format stores preset content only. Local revision state, an unsaved device edit buffer, and a verified device-stored slot are distinct application states and must not be inferred from this JSON file.
