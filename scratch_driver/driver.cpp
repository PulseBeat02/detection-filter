#include <cstdio>
#include "facedetectcnn.h"
#include "face_image.h"

int main()
{
    std::vector<unsigned char> image = face_image_create();
    std::vector<FaceRect> faces = objectdetect_cnn(image.data(), FACE_IMAGE_WIDTH, FACE_IMAGE_HEIGHT, FACE_IMAGE_STEP);
    printf("count %zu\n", faces.size());
    for (const FaceRect &f : faces)
        printf("score %.3f box %d %d %d %d\n", f.score, f.x, f.y, f.w, f.h);

    FILE *o = fopen("scratch_driver/out.ppm", "wb");
    fprintf(o, "P6 %d %d 255\n", FACE_IMAGE_WIDTH, FACE_IMAGE_HEIGHT);
    for (size_t i = 0; i < image.size(); i += 3)
    {
        fputc(image[i + 2], o);
        fputc(image[i + 1], o);
        fputc(image[i], o);
    }
    fclose(o);
    return 0;
}
