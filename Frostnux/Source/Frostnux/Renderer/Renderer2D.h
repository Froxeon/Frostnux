#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>
#include <cstdint>

namespace Frostnux
{

	struct alignas(16) Vertex2D
	{
		float x, y;
		float u, v;
		uint32_t rgba;
		uint8_t texId;
		uint8_t pad[3];
		float lx, ly;
		float radius;
		float bw, bh;
	};

	static_assert(sizeof(Vertex2D) == 48, "Vertex2D must be 16-byte aligned and 48 bytes in size, otherwise the vertex stride will span across cache lines");

	class Renderer2D
	{
	public:
		static void Init();
		static void Shutdown();
		static void Begin(float screenWidth, float screenHeight);
		static void End();

		static void DrawQuad(float x, float y, float w, float h, float r, float g, float b, float a);
		static void DrawRoundedQuad(float x, float y, float w, float h, float radius, float r, float g, float b, float a);
		static void DrawParallelogram(float x, float y, float w, float h, float skew, float r, float g, float b, float a);
		static void DrawParallelogramGradient(float x, float y, float w, float h, float skew, float r, float g, float b,
			float aLeftTop, float aRightTop, float aRightBottom, float aLeftBottom);

		static void DrawLine(float x1, float y1, float x2, float y2, float thickness, float r, float g, float b, float a);
		static void DrawTextQuad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, GLuint textureId, float r, float g, float b, float a);
		static void DrawCircle(float cx, float cy, float radius, float r, float g, float b, float a);
		static void DrawTriangle(float x1, float y1, float x2, float y2, float x3, float y3, float r, float g, float b, float a);

		static void DrawImageQuad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, GLuint textureId, float r, float g, float b, float a);

		static void PushClip(float x, float y, float w, float h);
		static void PopClip();
	private:
		static void Flush();
	};
}
