// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// Exports the static meshes a scene dump names (tools/scene_dump.lua) from the player's copy of the game, as glTF with
// their materials and textures (PNG), using CUE4Parse and the class layouts UE4SS dumped (.usmap).
// A material dump (tools/material_dump.lua) among the dumps adds every texture its materials name, as PNG beside the
// meshes (same folder layout), skipping ones already there.
// usage: Exporter GAME_DIR USMAP OODLE_DLL OUT_DIR DUMP.json [DUMP.json...]
//        Exporter GAME_DIR USMAP OODLE_DLL OUT_DIR --json|--texture|--texarray /Game/Path/Package [...]
//        Exporter GAME_DIR USMAP OODLE_DLL OUT_DIR --raw Path/File.ext [...]
//        Exporter GAME_DIR USMAP OODLE_DLL OUT_DIR --list FILE
//        Exporter GAME_DIR USMAP OODLE_DLL OUT_DIR --shaders
using System.Text.Json;
using CUE4Parse.Compression;
using CUE4Parse.Encryption.Aes;
using CUE4Parse.FileProvider;
using CUE4Parse.MappingsProvider;
using CUE4Parse.MappingsProvider.Usmap;
using CUE4Parse.UE4.Assets.Exports.StaticMesh;
using CUE4Parse.UE4.Assets.Exports.Texture;
using CUE4Parse_Conversion.Textures;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Versions;
using CUE4Parse_Conversion;
using CUE4Parse_Conversion.Options;

if (args.Length < 5) {
    Console.Error.WriteLine("usage: Exporter GAME_DIR USMAP OODLE_DLL OUT_DIR DUMP.json [DUMP.json...]");
    return 2;
}
string gameDir = args[0], usmap = args[1], oodle = args[2], outDir = args[3];
OodleHelper.Initialize(oodle);

var provider = new DefaultFileProvider(Path.Combine(gameDir, "PUKEY_GODDESS_SHOT_TRICK", "Content", "Paks"),
    SearchOption.TopDirectoryOnly, new VersionContainer(EGame.GAME_UE5_LATEST));
provider.MappingsContainer = new FileUsmapTypeMappingsProvider(usmap);
if (Environment.GetEnvironmentVariable("EXPORTER_SCRIPT") == "1") provider.ReadScriptData = true;  // --json then includes function bytecode
provider.Initialize();
provider.SubmitKey(new FGuid(), new FAesKey(new byte[32]));
provider.PostMount();
Console.WriteLine($"{provider.Files.Count} files mounted");

// --json: writes each named package's exports as JSON into OUT_DIR (a cooked material keeps its parameters' defaults).
void Json(string folder, string package) {
    var exports = provider.LoadPackage(package).GetExports();
    string json = Newtonsoft.Json.JsonConvert.SerializeObject(exports, Newtonsoft.Json.Formatting.Indented);
    File.WriteAllText(Path.Combine(folder, Path.GetFileName(package) + ".json"), json);
}

// --raw: writes each named game file (a path with the extension, e.g. PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Movie/Event/X.mp4) as-is into OUT_DIR
void Raw(string folder, string path) {
    string key = provider.Files.Keys.First(k => k.EndsWith(path, StringComparison.OrdinalIgnoreCase));
    File.WriteAllBytes(Path.Combine(folder, Path.GetFileName(key)), provider.Files[key].Read());
}

// --texture: decodes each named Texture2D package to OUT_DIR/<Name>.png (flat, with alpha)
void Picture(string folder, string package) {
    var png = new ExportOptions(textureFormat: ETextureFormat.Png);
    var texture = provider.LoadPackage(package).GetExports().OfType<UTexture2D>().First();
    CTexture decoded = TextureDecoder.Decode(texture, png) ?? throw new InvalidDataException("did not decode");
    byte[] bytes = TextureEncoder.Encode(decoded, png, out string extension);
    File.WriteAllBytes(Path.Combine(folder, Path.GetFileName(package) + "." + extension), bytes);
}

// --texarray: decodes every slice of each named Texture2DArray package to OUT_DIR/<Name>_NN.png
void PictureArray(string folder, string package) {
    var png = new ExportOptions(textureFormat: ETextureFormat.Png);
    var texture = provider.LoadPackage(package).GetExports().OfType<UTexture2DArray>().First();
    var slices = TextureDecoder.DecodeTextureArray(texture, png);
    for (int i = 0; i < slices.Length; i++) {
        byte[] bytes = TextureEncoder.Encode(slices[i], png, out string extension);
        File.WriteAllBytes(Path.Combine(folder, $"{Path.GetFileName(package)}_{i:00}.{extension}"), bytes);
    }
}

// --list FILE: many of the four in one run (tools/convert.py); each line "mode<TAB>folder under OUT_DIR<TAB>package or file".
var modes = new Dictionary<string, Action<string, string>> { ["json"] = Json, ["raw"] = Raw, ["texture"] = Picture, ["texarray"] = PictureArray };
if (args[4] == "--list" || modes.ContainsKey(args[4].TrimStart('-'))) {
    var wanted = args[4] == "--list"
        ? File.ReadAllLines(args[5]).Where(line => line != "").Select(line => line.Split('\t')).ToArray()
        : args.Skip(5).Select(name => new[] { args[4].TrimStart('-'), "", name }).ToArray();
    int lost = 0;
    Parallel.ForEach(wanted, new ParallelOptions { MaxDegreeOfParallelism = Math.Max(1, Environment.ProcessorCount / 2) }, line => {
        string folder = Path.Combine(outDir, line[1]);
        Directory.CreateDirectory(folder);
        try {
            modes[line[0]](folder, line[2]);
        } catch (Exception e) {
            Interlocked.Increment(ref lost);
            Console.WriteLine($"FAIL {line[2]}: {e.GetType().Name}: {e.Message}");
        }
    });
    Console.WriteLine($"{wanted.Length - lost} of {wanted.Length} written");
    return lost == 0 ? 0 : 1;
}

// --shaders: writes the io store's shader chunks to OUT_DIR/<chunk id in hex>.bin (the .ushaderbytecode archive, from --raw, says what is in each)
if (args[4] == "--shaders") {
    Directory.CreateDirectory(outDir);
    foreach (var reader in provider.MountedVfs.OfType<CUE4Parse.UE4.IO.IoStoreReader>()) {
        int written = 0;
        foreach (var id in reader.TocResource.ChunkIds) {
            byte[] name = System.Runtime.InteropServices.MemoryMarshal.AsBytes(new[] { id }.AsSpan()).ToArray();
            if (name.Length != 12 || name[11] != 9) continue;  // shader code in this game (EIoChunkType)
            File.WriteAllBytes(Path.Combine(outDir, Convert.ToHexString(name).ToLowerInvariant() + ".bin"), reader.Read(id));
            written++;
        }
        var types = reader.TocResource.ChunkIds.Select(i => System.Runtime.InteropServices.MemoryMarshal.AsBytes(new[] { i }.AsSpan())[11]).GroupBy(t => t).Select(g => $"{g.Key}:{g.Count()}");
        Console.WriteLine($"{reader.Name}: {written} shader chunks (chunk types {string.Join(" ", types)})");
    }
    return 0;
}

var meshes = new SortedSet<string>();
var textures = new SortedSet<string>();
foreach (string dump in args.Skip(4)) {
    using var document = JsonDocument.Parse(File.ReadAllText(dump));
    if (document.RootElement.TryGetProperty("materials", out JsonElement materialTable)) {
        foreach (JsonProperty material in materialTable.EnumerateObject())
            foreach (JsonProperty texture in material.Value.GetProperty("textures").EnumerateObject())
                textures.Add(texture.Value.GetString()!.Split(' ', 2)[1]);  // "Texture2D /Game/Path/T_X.T_X"
        continue;
    }
    foreach (JsonElement component in document.RootElement.GetProperty("meshes").EnumerateArray()) {
        if (component.TryGetProperty("mesh", out JsonElement mesh) && mesh.ValueKind == JsonValueKind.String)
            meshes.Add(mesh.GetString()!.Split(' ', 2)[1]);  // "StaticMesh /Game/Path/SM_X.SM_X"
    }
}
Console.WriteLine($"{meshes.Count} meshes named");

var options = new ExportOptions(meshFormat: EMeshFormat.Gltf2, naniteMeshFormat: ENaniteMeshFormat.NoNanite,
    meshQuality: EMeshQuality.Highest, textureFormat: ETextureFormat.Png, exportMaterials: true);
var session = new ExportSession(null!);
int done = 0, failed = 0;
foreach (string objectPath in meshes) {
    try {
        // A few names differ in letter case between the component and the package (Bone_1.bone_1): then the
        // package's static mesh.
        UStaticMesh mesh = provider.TryLoadPackageObject<UStaticMesh>(objectPath, out UStaticMesh? found) && found != null
            ? found
            : provider.LoadPackage(objectPath.Split('.')[0]).GetExports().OfType<UStaticMesh>().First();
        session.Add(mesh);
        done++;
    } catch (Exception e) {
        failed++;
        Console.WriteLine($"FAIL {objectPath}: {e.GetType().Name}: {e.Message}");
    }
}
var result = meshes.Count > 0 ? await session.RunAsync(outDir, options, null!, CancellationToken.None) : null;
Console.WriteLine($"{textures.Count} textures named");
var textureInfo = new Dictionary<string, object>();
foreach (string objectPath in textures) {
    string relative = objectPath.Split('.')[0];
    relative = relative.StartsWith("/Game/") ? "PUKEY_GODDESS_SHOT_TRICK/Content/" + relative[6..] : relative.StartsWith("/Engine/") ? "Engine/Content/" + relative[8..] : relative.TrimStart('/');
    string target = Path.Combine(outDir, relative + ".png");
    try {
        var texture = provider.LoadPackageObject<UTexture>(objectPath);
        textureInfo[objectPath] = new { file = relative + ".png", srgb = texture.SRGB, compression = texture.CompressionSettings.ToString(),
                                        width = (texture as UTexture2D)?.PlatformData?.SizeX, height = (texture as UTexture2D)?.PlatformData?.SizeY };
        if (File.Exists(target))
            continue;
        CTexture? decoded = TextureDecoder.Decode(texture, options);
        if (decoded == null && texture is not UTexture2D) { Console.WriteLine($"{objectPath}: no picture of its own (a film's)"); continue; }
        if (decoded == null) { failed++; Console.WriteLine($"FAIL {objectPath}: did not decode"); continue; }
        byte[] png = TextureEncoder.Encode(decoded, options, out string extension);
        Directory.CreateDirectory(Path.GetDirectoryName(target)!);
        File.WriteAllBytes(Path.ChangeExtension(target, extension), png);
    } catch (Exception e) {
        failed++;
        Console.WriteLine($"FAIL {objectPath}: {e.GetType().Name}: {e.Message}");
    }
}
File.WriteAllText(Path.Combine(outDir, "textures.json"), JsonSerializer.Serialize(textureInfo, new JsonSerializerOptions { WriteIndented = true }));
Console.WriteLine($"session: {result}");
Console.WriteLine($"{done} exported, {failed} failed");
return failed == 0 ? 0 : 1;
