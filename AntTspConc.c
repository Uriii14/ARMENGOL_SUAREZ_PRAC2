#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <time.h>

#include "Ant.h"

// Prototipos Funciones:

int main(int argc, char **argv)
{
    char *CiudadesFileName=NULL, *SolucionFileName=NULL;
    int NIteraciones=DN_ITERACIONES, NThreads=1;
    int par;
    TAnt MejorHormiga;
    struct timespec inicio, fin;

    // Procesar argumentos
    if (argc > 11) {
        fprintf(stderr, "Uso: AntTspSec [-c <fic_ciudades>] [-s <fichero_sol>] [-h <num_hormigas>] [-i <num_iteraciones>] [-t <num_hilos>]\n");
        return 1;
    }

    // Procesar parámetros opcionales
    for(par=1; par<argc && argv[par][0]=='-'; par++)
    {
        if (argv[par][0]=='-')
        {
            switch(argv[par][1])
            {
                case 'c':
                    CiudadesFileName = argv[++par];
                    break;

                case 's':
                    SolucionFileName = argv[++par];
                    break;

                case 'h':
                    NHormigas = atoi(argv[++par]);
                    break;

                case 'i':
                    NIteraciones = atoi(argv[++par]);
                    break;

                case 't':
                    NThreads = atoi(argv[++par]);
                    break;

                default:
                    fprintf(stderr, "Error, el parametro opcional %d es incorrecto (%s).\n", par, argv[par]);
                    return 2;
            }
        }
    }

    //srand(time(NULL));
    srand(5);

    if (CiudadesFileName==NULL)
        Inicializar_Ciudades_Random();
    else
        Inicializar_Ciudades_Fichero(CiudadesFileName);

    // Reservar memoria hormigas
    Hormigas = malloc(sizeof(TAnt)*NHormigas);
    if (Hormigas==NULL)  {
        fprintf(stderr,"[Main] Error reserva memoria vector hormigas.\n");
        exit(5);
    }

    //double inicio = clock();
    clock_gettime(CLOCK_MONOTONIC, &inicio);

    MejorHormiga.Longitud = 1e30;

    /* Bucle principal del algoritmo. Que ejecuta N Iteraciones. */
    for(Iteracion=1; Iteracion<=NIteraciones; Iteracion++)
    {
        // Se procesan todas las hormigas en cada iteración.
        // Para que se cumplan las condiciones de no peligro que exponemos deben respetarse los procesos.
        // Aquí es donde usamos las variables de condicion, para crear las siguientes barreras entre procesos:
        // Que no se deposite hasta que todos hayan construido (B-E).
        // Que no se evapore hasta que todos hayan dipositado (E-D).
        // Que no se empieze otra vez hasta que se haya evaporado (D-A').
        for(int k=0; k<NHormigas; k++)
        {
            // A. Reiniciar Hormiga. Varios hilos a la vez, pero cada hilo toca la suya, no hay peligro de concurrencia.
            memset(&(Hormigas[k]),0,sizeof(TAnt));

            // B. Construir ruta de la hormiga. Hay concurrencia, porque puede haber varias hormigas que quieran ir por la misma arista
            // Pero las feromonas solo se leen aquí, así que no hay peligro.
            CrearSolucion(&(Hormigas[k]));

            // C. Se actualiza la mejor solución. Hay peligro, todas los hilos escriben sobre MejorHormiga.
            // Usaremos Mutex, que actualizara de 1 en 1.
            if(Hormigas[k].Longitud < MejorHormiga.Longitud) {
                memcpy(&MejorHormiga,&(Hormigas[k]),sizeof(TAnt));
                printf("\nIter %d Mejor -> ",Iteracion);
                MostrarHormiga(&MejorHormiga);
                printf("\n");
            }
        }

        // D. Se evaporan las feromonas. Lo gestiona un solo hilo, no hay peligro
        EvaporarFeromonas();

        // E. Se depositan nuevas feromonas asociadas con los nuevos caminos/soluciones.
        // Todos los hilos escriben en MatrizFeromonas, hay peligro de concurrencia. Usaremos Mutex.
        DepositarFeromonas();

        if(Iteracion % 100 == 0 || Iteracion == 1) {
            printf("\rIter %d Mejor Camino ==>  %.1f.                                                                                   ",Iteracion, MejorHormiga.Longitud);
            //MostrarHormiga(&MejorHormiga);
        }
    }

    // Mostramos mejor solución por pantalla.
    //double t = (double)(clock() - inicio) / CLOCKS_PER_SEC;
    clock_gettime(CLOCK_MONOTONIC, &fin);
    double tiempo_total = (fin.tv_sec - inicio.tv_sec) +
                          (fin.tv_nsec - inicio.tv_nsec) / 1e9;
    printf("\n[TSP] Tiempo requerido solventar TSP con %d ciudades: %05.6f secs con %d hormigas, %d Threads y %d iteraciones.\n", NCiudades, tiempo_total, NHormigas, NThreads, Iteracion-1);
    printf("      Mejor solución encontrada con longitud %.1f:",MejorHormiga.Longitud);
    MostrarHormiga(&MejorHormiga);
    printf("\n");

    // Escritura solución en fichero salida.
    if (SolucionFileName!=NULL)
    {
        FILE *f = fopen(SolucionFileName, "w");
        if (f==NULL) {
            fprintf(stderr, "Error abrir fichero solución %s.\n",SolucionFileName);
            return 2;
        }
        fprintf(f,"\n[TSP] Tiempo requerido solventar TSP con %d ciudades: %05.6f secs con %d hormigas, %d Threads y %d iteraciones.\n", NCiudades, tiempo_total, NHormigas, NThreads, Iteracion-1);
        fprintf(f,"      Mejor solución encontrada con longitud %.1f:",MejorHormiga.Longitud);
        MostrarHormigaFichero(&MejorHormiga, f);
    }

    return 0;
}
