package pdsms;

import java.awt.image.BufferedImage;
import java.io.File;
import java.io.PrintWriter;
import java.util.ArrayList;
import javax.imageio.ImageIO;
import tileset.Face;
import tileset.Tile;
import tileset.Tileset;
import tileset.TilesetIO;
import tileset.TilesetMaterial;

public final class ExportTileset {
    private static void writeFace(PrintWriter out, Face face) {
        out.print("f");
        for (int i = 0; i < face.vInd.length; i++)
            out.printf(" %d/%d", face.vInd[i], face.tInd[i]);
        out.println();
    }

    private static String safe(String value) {
        String result = value == null ? "tile" : value.replaceAll("[^A-Za-z0-9._-]+", "_");
        return result.isEmpty() ? "tile" : result;
    }

    public static void main(String[] args) throws Exception {
        if (args.length != 3)
            throw new IllegalArgumentException("usage: ExportTileset input.pdsts output-dir prefix");
        File output = new File(args[1]);
        output.mkdirs();
        Tileset tileset = TilesetIO.readTilesetFromFile(args[0]);
        tileset.loadTextureImgs();
        String[] imageFiles = new String[tileset.getMaterials().size()];
        for (int i = 0; i < imageFiles.length; i++) {
            TilesetMaterial material = tileset.getMaterial(i);
            BufferedImage image = material.getTextureImg();
            String name = String.format("material_%03d_%s.png", i, safe(material.getImageName()));
            imageFiles[i] = name;
            if (image != null)
                ImageIO.write(image, "png", new File(output, name));
        }
        try (PrintWriter index = new PrintWriter(new File(output, "index.tsv"), "UTF-8")) {
            for (int tileIndex = 0; tileIndex < tileset.size(); tileIndex++) {
                Tile tile = tileset.get(tileIndex);
                String id = String.format("%s_%04d", safe(args[2]), tileIndex);
                File objFile = new File(output, id + ".obj");
                File mtlFile = new File(output, id + ".mtl");
                try (PrintWriter mtl = new PrintWriter(mtlFile, "UTF-8")) {
                    for (int materialId = 0; materialId < imageFiles.length; materialId++) {
                        mtl.printf("newmtl material_%d%n", materialId);
                        mtl.println("Kd 1 1 1");
                        mtl.printf("map_Kd %s%n", imageFiles[materialId]);
                    }
                }
                try (PrintWriter obj = new PrintWriter(objFile, "UTF-8")) {
                    obj.printf("mtllib %s%n", mtlFile.getName());
                    ArrayList<Float> vertices = tile.getVertexCoordsObj();
                    for (int i = 0; i + 2 < vertices.size(); i += 3)
                        obj.printf("v %.9g %.9g %.9g%n", vertices.get(i), vertices.get(i + 2), -vertices.get(i + 1));
                    ArrayList<Float> uvs = tile.getTextureCoordsObj();
                    for (int i = 0; i + 1 < uvs.size(); i += 2)
                        obj.printf("vt %.9g %.9g%n", uvs.get(i), 1.0f - uvs.get(i + 1));
                    ArrayList<Integer> materialIds = tile.getTextureIDs();
                    for (int group = 0; group < materialIds.size(); group++) {
                        obj.printf("usemtl material_%d%n", materialIds.get(group));
                        for (Face face : tile.getFaceIndTriOfTex(group))
                            writeFace(obj, face);
                        for (Face face : tile.getFaceIndQuadOfTex(group)) {
                            Face a = new Face(false);
                            Face b = new Face(false);
                            int[] ai = {0, 1, 2};
                            int[] bi = {0, 2, 3};
                            for (int corner = 0; corner < 3; corner++) {
                                a.vInd[corner] = face.vInd[ai[corner]];
                                a.tInd[corner] = face.tInd[ai[corner]];
                                b.vInd[corner] = face.vInd[bi[corner]];
                                b.tInd[corner] = face.tInd[bi[corner]];
                            }
                            writeFace(obj, a);
                            writeFace(obj, b);
                        }
                    }
                }
                index.printf("%s\t%d\t%d\t%s%n", id, tile.getWidth(), tile.getHeight(), safe(tile.getObjFilename()));
            }
        }
    }
}
