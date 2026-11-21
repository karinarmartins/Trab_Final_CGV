// Testes de intersecção. Veja a descrição de cada um em collisions.h.

#include <cmath>
#include <algorithm>
#include <glm/glm.hpp>

#include "collisions.h"

bool Intersecao_AABB_AABB(const AABB& a, const AABB& b)
{
    // As caixas se sobrepõem se, e somente se, os intervalos se sobrepõem
    // nos três eixos.
    return a.min.x < b.max.x && a.max.x > b.min.x
        && a.min.y < b.max.y && a.max.y > b.min.y
        && a.min.z < b.max.z && a.max.z > b.min.z;
}

bool Intersecao_Esfera_AABB(glm::vec3 centro, float raio, const AABB& caixa)
{
    // Ponto da caixa mais próximo do centro da esfera
    glm::vec3 p = glm::clamp(centro, caixa.min, caixa.max);
    glm::vec3 d = centro - p;
    return glm::dot(d, d) < raio * raio;
}

bool Intersecao_Raio_PlanoY(const Raio& r, float altura, float& t)
{
    // Plano: y = altura. Raio: p(t) = o + t*d.  =>  t = (altura - o.y) / d.y
    if (std::fabs(r.direcao.y) < 1e-6f)
        return false; // raio paralelo ao plano

    t = (altura - r.origem.y) / r.direcao.y;
    return t > 0.0f;
}

bool Intersecao_Raio_AABB(const Raio& r, const AABB& caixa, float& t)
{
    // Para cada eixo, calculamos o intervalo de t em que o raio está entre os
    // dois planos ("slab") da caixa. O raio acerta a caixa se a intersecção
    // dos três intervalos não for vazia.
    float tmin = -1e30f;
    float tmax =  1e30f;

    for (int i = 0; i < 3; ++i)
    {
        if (std::fabs(r.direcao[i]) < 1e-8f)
        {
            // Raio paralelo a este slab: precisa começar dentro dele
            if (r.origem[i] < caixa.min[i] || r.origem[i] > caixa.max[i])
                return false;
        }
        else
        {
            float t1 = (caixa.min[i] - r.origem[i]) / r.direcao[i];
            float t2 = (caixa.max[i] - r.origem[i]) / r.direcao[i];
            if (t1 > t2) std::swap(t1, t2);
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            if (tmin > tmax)
                return false;
        }
    }

    if (tmax < 0.0f)
        return false; // caixa atrás da origem do raio

    t = (tmin > 0.0f) ? tmin : tmax;
    return true;
}

bool Intersecao_PontoXZ_AABB(float x, float z, const AABB& caixa)
{
    return x >= caixa.min.x && x <= caixa.max.x
        && z >= caixa.min.z && z <= caixa.max.z;
}
