#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>

#include "Ant.h"

// Parametros que recibe cada hilo: id y hormigas que le corresponden
typedef struct {
    int id;
    int inicio;     //Primera hormiga
    int fin;        // Ultima hormiga. Formato [inicio, fin)
    unsigned int semilla;   // Semilla del hilo
} TParamHilo;

// Repartimos las hormigas entre los hilos de forma que quede equilibrado. Para hacerlo dividimos de forma entera y
// Calculamos el residuo. Como este no puede ser mayor que el numero de hilos, sumaremos 1 a los primeros hilos hasta
// Quedarnos sin residuo.
void RepartirHormigas(TParamHilo *parametros, int nHilos, int nHormigas){
    int base = nHormigas / nHilos;
    int residuo = nHormigas % nHilos;
    int siguiente = 0;

    for( int hilo = 0; hilo < nHilos; hilo++){
        int hormigasHilo = base;    // Adjudicamos la division entera por defecto.
        if ( hilo < residuo ){        // Si el hilo es menor que el residuo le toca +1.
            hormigasHilo++;
        }

        parametros[hilo].id = hilo;         // Guardamos el id del hilo.
        parametros[hilo].semilla = DSEMILLA + hilo;     // Cada hilo empieza con una semilla distinta.
        parametros[hilo].inicio = siguiente;    // Guardamos el inicio.
        parametros[hilo].fin = siguiente + hormigasHilo;    // Definimos el final como inicio + las hormigas que le toquen a este hilo.
        siguiente = parametros[hilo].fin;       // Actualizamos el inicio del siguiente hilo, colocandolo en nuestro actual final.
                                                // Esto porque hilo0 [inicio0, fin0), entonces hilo1 tiene que coger [fin0=incio1, fin1).
        
    }
}

// Funcion que ejecuta cada hilo, que recibe un puntero a su TParamHilo.
void *FuncionHilo(void *arg){                   // Para crear pthreads necesitamos un puntero generico
    TParamHilo *param = (TParamHilo *) arg;     // Aqui lo convertimos a un TParamHilo otra vez.
    
    printf("Soy hilo %d y tengo las hormigas de %d a %d.\n", param->id, param->inicio, param->fin-1);
    return NULL;
}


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
    srand(DSEMILLA);
    unsigned int semilla = DSEMILLA;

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

    // Ajustamos numero de hilos: minimo 1 y max 1 por hormiga
    if (NThreads > NHormigas){ NThreads = NHormigas; }
    if (NThreads < 1 ){ NThreads = 1; }

    // Repartir hormigas entre hilos
    TParamHilo *Parametros = malloc(sizeof(TParamHilo)*NThreads);
    if ( Parametros==NULL ){
        fprintf(stderr, "MAIN: Error en la reserva de memoria para los parametros de los hilos.\n");
        exit(5);        // No hay memoria para guardar los parametros de las hormigas.
    }
    RepartirHormigas(Parametros, NThreads, NHormigas);

    // DEBUG: mostrar qué hormigas le tocan a cada hilo
    for (int hilo=0; hilo<NThreads; hilo++)
        printf("Hilo %d: hormigas de %d a %d\n", Parametros[hilo].id, Parametros[hilo].inicio, Parametros[hilo].fin-1);

    // CREACION HILOS
    // Reservamos memoria para los id de los hilos (thread ids)
    pthread_t *Tids = malloc(sizeof(pthread_t)*NThreads);
    if( Tids == NULL) {
        fprintf(stderr, "MAIN: Error en la reserva de memoria para los ThreadIDs.\n");
        exit(5);
    }
    // Creacion de los hilos
    for( int hilo = 0; hilo < NThreads; hilo++){
        // phtrad_create( donde guardamos el identificador del hilo (Tids), 
        //                atributos por defecto,
        //                funcion a ejecutar,
        //                que le pasamos (Parametros[hilo], cada uno recibe el suyo para que no se pisen)).
        if( pthread_create(&Tids[hilo], NULL, FuncionHilo, &Parametros[hilo]) != 0){
            fprintf(stderr, "MAIN: Error al crear el hilo %d.\n", hilo);
            // Cancelamos los hilos que ya se habian creado.
            for (int i=0; i<hilo; i++)
                pthread_cancel(Tids[i]);
            exit(6);    // Retornaremos exit 6 si hay error en crear hilos.
        }
    }
    // Si estamos aqui es que no ha habido problema. Esperamos a que esten todos (join).
    for( int hilo = 0; hilo < NThreads; hilo++){
        if( pthread_join(Tids[hilo], NULL) != 0){
            fprintf(stderr, "MAIN: Error al esperar al hilo %d.\n", hilo);
            exit(7);    // Retornaremos exit 7 si hay error en esperar hilos.
        }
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
            CrearSolucion(&(Hormigas[k]), &semilla);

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
