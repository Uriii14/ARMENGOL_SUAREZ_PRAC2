/* ---------------------------------------------------------------
Práctica 2.
Código fuente: AntTspSec.zip
Grau Informàtica
49382722C Oriol Armengol Capdevila.
48056595G Pol Suárez Giménez.
--------------------------------------------------------------- */

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <time.h>
#include <pthread.h>

#include "Ant.h"

// Variables globales compartidas por los hilos
TAnt MejorHormiga;
int numMejorHormiga;    // Numero de la hormiga de la mejor solución, para el desempate.
int NIteraciones = DN_ITERACIONES;
int NThreads = 1;

// Protección de MejorHormiga (etapa C)
pthread_mutex_t MutexMejor = PTHREAD_MUTEX_INITIALIZER;
// Protección de la modificacion resultante del Depósito de feromonas
pthread_mutex_t MutexFeromonas = PTHREAD_MUTEX_INITIALIZER;
// Barreras entre fases. Interactuan los hilos y el main, pasan a variables de condicion.
// pthread_barrier_t BarreraConstruido; PASA A SER:
int HilosConstruidos = 0;   // Contador de hilos que ya han terminado de construir.
pthread_mutex_t MutexConstruido = PTHREAD_MUTEX_INITIALIZER;    // Mutex protege HilosConstruidos.
pthread_cond_t CondConstruido = PTHREAD_COND_INITIALIZER;       // Variable de condicion.
// pthread_barrier_t BarreraEvaporacion; PASA A SER:
int IteracionEvaporada = 0; // Ultima iteracion realizada por el main.
pthread_mutex_t MutexEvaporacion = PTHREAD_MUTEX_INITIALIZER;   // Protege IteracionEvaporada.
pthread_cond_t CondEvaporacion = PTHREAD_COND_INITIALIZER;

// Barrera entre fases, solo interactuan hilos, seguirá siendo barrera.
pthread_barrier_t BarreraDeposito;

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

// Manejador de cancelacion para que si un hilo se cancela mientras tiene el mutex, lo libere.
void LiberarMutex(void *mutex){
    pthread_mutex_unlock((pthread_mutex_t *) mutex);
}

// Funcion que ejecuta cada hilo, que recibe un puntero a su TParamHilo.
void *FuncionHilo(void *arg){                   // Para crear pthreads necesitamos un puntero generico
    TParamHilo *param = (TParamHilo *) arg;     // Aqui lo convertimos a un TParamHilo otra vez.
    unsigned int semilla_hilo = param->semilla;  // Copia local para que cada hilo modifique la suya
    // Desactivamos la cancelacion, porque no queremos que un hilo se cancele en un mal momento.
    // Solo la permitiremos mientras esperamos la evaporacion.
    pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, NULL);
    
    // Se procesan todas las hormigas en cada iteración.
    // Para que se cumplan las condiciones de no peligro que exponemos deben respetarse los procesos.
    // Aquí es donde usamos las variables de condicion y barreras, para crear las siguientes barreras entre procesos:
    // Que no se evapore hasta que todos hayan construido (B-D). Variable condicion.
    // Que no se deposite hasta que se haya evaporado (D-E). Variable condicion.
    // Que no se empiece otra vez hasta que todos hayan depositado (E-A'). Barrera.
    for(int iter=1; iter <= NIteraciones; iter++){
        for(int k = param->inicio; k<param->fin; k++){
    
            // A. Reiniciar Hormiga. Varios hilos a la vez, pero cada hilo toca la suya, no hay peligro de concurrencia.
            memset(&(Hormigas[k]),0,sizeof(TAnt));

            // B. Construir ruta de la hormiga. Hay concurrencia, porque puede haber varias hormigas que quieran ir por la misma arista
            // Pero las feromonas solo se leen aquí, así que no hay peligro.
            CrearSolucion(&(Hormigas[k]), &semilla_hilo);

            // C. Se actualiza la mejor solución. Hay peligro, todas los hilos escriben sobre MejorHormiga.
            // Usaremos Mutex, que actualizara de 1 en 1.
            pthread_mutex_lock(&MutexMejor);    // Activamos Mutex
            if( Hormigas[k].Longitud < MejorHormiga.Longitud ||
                ( Hormigas[k].Longitud == MejorHormiga.Longitud && k < numMejorHormiga )) {     // Empate
                memcpy(&MejorHormiga,&(Hormigas[k]),sizeof(TAnt));
                numMejorHormiga = k;        // Actualizamos el numero de la mejor.
                printf("\nIter %d Mejor -> ",iter);
                MostrarHormiga(&MejorHormiga);
                printf("\n");
            }
            pthread_mutex_unlock(&MutexMejor);  // Desactivamos
        }

        // pthread_barrier_wait(&BarreraConstruido);   // Avisamos de que hemos construido todo.
        // Ahora con variable de condición.
        pthread_mutex_lock(&MutexConstruido);
        HilosConstruidos++;
        if(HilosConstruidos == NThreads){   // Si eres el último hilo que queda, avisas al main
            pthread_cond_signal(&CondConstruido);
        }
        pthread_mutex_unlock(&MutexConstruido);

        // pthread_barrier_wait(&BarreraEvaporacion);    // Esperamos a que el main actualice las feromonas
        // Ahora con variable de condición. En este caso los hilos esperan con while a que el main termine.
        pthread_mutex_lock(&MutexEvaporacion);
        pthread_cleanup_push(LiberarMutex, &MutexEvaporacion);  // Indica que si cancelan aquí, que libere el mutex antes de terminar.
        pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, NULL);    // Unico punto de seguridad para cancelar.

        // Si el main esta por detras mia, IE < iter, espero. Se rompe cuando el main termina porque entonces IE=iter y sale del while.
        while(IteracionEvaporada < iter){   
            pthread_cond_wait(&CondEvaporacion, &MutexEvaporacion); // Duerme esperando CondEvaporacion y libera MutexEvaporacion.
        }
        pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, NULL);   // Ya no es seguro cancelar, desactivamos.
        pthread_cleanup_pop(1);     // El push decia al hilo que liberara el mutex, pthread_mutex_unlock.
                                    // Al hacer pop(1) hacemos caso a la indiciacion. pop(0) la ignoraria.

        // E. Se depositan nuevas feromonas asociadas con los nuevos caminos/soluciones.
        // Todos los hilos escriben en MatrizFeromonas, hay peligro de concurrencia. Usaremos Mutex.
        pthread_mutex_lock(&MutexFeromonas);
        DepositarFeromonas(param->inicio, param->fin);
        pthread_mutex_unlock(&MutexFeromonas);

        pthread_barrier_wait(&BarreraDeposito);

    }
    return NULL;
}

// Prototipos Funciones:

int main(int argc, char **argv)
{
    char *CiudadesFileName=NULL, *SolucionFileName=NULL;
    int par;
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
    // Preparamos todo ANTES de crear los hilos.
    MejorHormiga.Longitud = 1e30;
    numMejorHormiga = NHormigas;    // Inicializamos a un valor que no puede llegar ninguna, ya que van de 0 a NHormigas-1.
    if( 
        // pthread_barrier_init(&BarreraConstruido, NULL, NThreads+1) != 0 ||       AHORA ES VARIABLE DE CONDICION.
        // pthread_barrier_init(&BarreraEvaporacion, NULL, NThreads+1) != 0 ||      AHORA ES VARIABLE DE CONDICION.
        pthread_barrier_init(&BarreraDeposito, NULL, NThreads) != 0){       // Inicializada en NThreads ya que el main no participa.
        fprintf(stderr, "MAIN: Error al inicializar las barreras.\n");
        exit(8);
    }

    //double inicio = clock();
    clock_gettime(CLOCK_MONOTONIC, &inicio);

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
            for( int i = 0; i < hilo; i++){
                pthread_join(Tids[i], NULL);    // Cancel solo deja la peticion, con join esperamos a que todos acaben y la cumplan.
            }
            exit(6);    // Retornaremos exit 6 si hay error en crear hilos.
        }
    }


    /* Bucle principal del algoritmo. Que ejecuta N Iteraciones. */
    for(Iteracion=1; Iteracion<=NIteraciones; Iteracion++)
    {
        // Sacamos el bucle que reinicia, construye y actualiza la mejor solución, pasa a FuncionHilo

        // pthread_barrier_wait(&BarreraConstruido);   // Esperamos a todos construidos.
        // Ahora con variable de condicion:
        pthread_mutex_lock(&MutexConstruido);
        while(HilosConstruidos < NThreads){
            // Duerme esperando CondConstruido y liberando MutexConstruido para que los hilos puedan usarlo, porque lo tiene él de inicio.
            pthread_cond_wait(&CondConstruido, &MutexConstruido);   
        }
        HilosConstruidos = 0;       // Reiniciamos para la siguiente iteracion.
        pthread_mutex_unlock(&MutexConstruido);


        // D. Se evaporan las feromonas. Lo gestiona un solo hilo, no hay peligro.
        EvaporarFeromonas();

        if(Iteracion % 100 == 0 || Iteracion == 1) {
            printf("\rIter %d Mejor Camino ==>  %.1f.                                                                                   ",Iteracion, MejorHormiga.Longitud);
            //MostrarHormiga(&MejorHormiga);
        }

        // pthread_barrier_wait(&BarreraEvaporacion);  // Evaporacion completada, listos para lanzar hilos para depósito.
        // Ahora con variable de condicion:
        pthread_mutex_lock(&MutexEvaporacion);
        IteracionEvaporada = Iteracion;
        pthread_cond_broadcast(&CondEvaporacion);   // Hace broadcast a todos los hilos avisando que ha modificado IteracionEvaporada
        pthread_mutex_unlock(&MutexEvaporacion);
        
        // Aquí no hace falta la BarreraDepósito ya que el main no espera, pues no participa en el depósito.
    }

    // Esperamos a que esten todos (join).
    for( int hilo = 0; hilo < NThreads; hilo++){
        if( pthread_join(Tids[hilo], NULL) != 0){
            fprintf(stderr, "MAIN: Error al esperar al hilo %d.\n", hilo);
            exit(7);    // Retornaremos exit 7 si hay error en esperar hilos.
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
        fclose(f);      // Cerramos el fichero de salida.
    }

    // Liberamos toda la memoria reservada.
    free(Hormigas);
    free(Parametros);
    free(Tids);
    LiberarMatrizDistancias(MatrizDistancias);
    LiberarMatrizDistancias(MatrizFeromonas);

    // Destrucción de los mecanismos de sincronizacion.
    pthread_barrier_destroy(&BarreraDeposito);
    pthread_cond_destroy(&CondConstruido);
    pthread_cond_destroy(&CondEvaporacion);

    pthread_mutex_destroy(&MutexMejor);
    pthread_mutex_destroy(&MutexConstruido);
    pthread_mutex_destroy(&MutexEvaporacion);
    pthread_mutex_destroy(&MutexFeromonas);

    return 0;
}
