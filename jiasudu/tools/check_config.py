"""Check critical .ioc/HAL settings and DMA routing; optional CubeMX reference."""
from pathlib import Path
import argparse
import re

ROOT=Path(__file__).resolve().parents[1]


def check(reference=None):
    text=(ROOT/'acquisition.ioc').read_text(encoding='utf-8-sig')
    ioc=dict(line.split('=',1) for line in text.splitlines() if '=' in line and not line.startswith('#'))
    board=(ROOT/'Core/Src/board.c').read_text()
    hal=(ROOT/'Core/Inc/stm32f1xx_hal_conf.h').read_text()
    pairs={
        'Mcu.CPN':'STM32F103C8T6','Mcu.Package':'LQFP48',
        'RCC.HSE_VALUE':'8000000','RCC.PLLMUL':'RCC_PLL_MUL9',
        'RCC.APB1CLKDivider':'RCC_HCLK_DIV2','SPI1.CLKPolarity':'SPI_POLARITY_HIGH',
        'SPI1.CLKPhase':'SPI_PHASE_2EDGE','SPI1.BaudRatePrescaler':'SPI_BAUDRATEPRESCALER_128',
        'SPI1.NSS':'SPI_NSS_SOFT','SPI1.DataSize':'SPI_DATASIZE_8BIT',
        'USART1.BaudRate':'3000000','Dma.SPI1_RX.0.Instance':'DMA1_Channel2',
        'Dma.SPI1_TX.1.Instance':'DMA1_Channel3','Dma.USART1_TX.2.Instance':'DMA1_Channel4',
        'PA5.Signal':'SPI1_SCK','PA6.Signal':'SPI1_MISO','PA7.Signal':'SPI1_MOSI',
        'PA9.Signal':'USART1_TX','PA10.Signal':'USART1_RX','PB0.Signal':'GPXTI0',
        'PA4.PinState':'GPIO_PIN_SET','ProjectManager.StackSize':'0x1000',
        'ProjectManager.HeapSize':'0x0'}
    for key,value in pairs.items():
        assert ioc.get(key)==value, (key,ioc.get(key),value)
    tokens=['RCC_PLL_MUL9','RCC_HCLK_DIV2','SPI_POLARITY_HIGH','SPI_PHASE_2EDGE',
            'SPI_BAUDRATEPRESCALER_128','SPI_NSS_SOFT','SPI_DATASIZE_8BIT',
            'UART_WORDLENGTH_8B','UART_STOPBITS_1','UART_PARITY_NONE',
            'UART_MODE_TX_RX','UART_HWCONTROL_NONE','UART_OVERSAMPLING_16',
            'GPIO_MODE_IT_RISING','__HAL_AFIO_REMAP_SWJ_NOJTAG']
    for token in tokens:
        assert token in board, token
    sensor=(ROOT/'App/sensor.c').read_text()
    assert 'n < 16U ? SPI_BAUDRATEPRESCALER_128 : FIFO_SPI_PRESCALER' in sensor
    assert '#define FIFO_SPI_PRESCALER (APP_SPI_FIFO_DIVIDER == 32U ? SPI_BAUDRATEPRESCALER_32 : SPI_BAUDRATEPRESCALER_16)' in sensor
    assert 'MODIFY_REG(hspi1.Instance->CR1, SPI_CR1_BR, prescaler)' in sensor
    assert re.search(r'BaudRate\s*=\s*APP_UART_BAUD',board)
    assert '#define APP_UART_BAUD 3000000U' in (ROOT/'App/config.h').read_text()
    assert '#define HSE_VALUE 8000000U' in hal
    for name,ch,priority,direction in [('SPI1_RX',2,'VERY_HIGH','PERIPH_TO_MEMORY'),
                                      ('SPI1_TX',3,'HIGH','MEMORY_TO_PERIPH'),
                                      ('USART1_TX',4,'MEDIUM','MEMORY_TO_PERIPH')]:
        index={'SPI1_RX':0,'SPI1_TX':1,'USART1_TX':2}[name]
        prefix=f'Dma.{name}.{index}.'
        for key,value in dict(Priority='DMA_PRIORITY_'+priority, Direction='DMA_'+direction,
                              MemInc='DMA_MINC_ENABLE',PeriphInc='DMA_PINC_DISABLE',
                              Mode='DMA_NORMAL',MemDataAlignment='DMA_MDATAALIGN_BYTE',
                              PeriphDataAlignment='DMA_PDATAALIGN_BYTE').items():
            assert ioc[prefix+key]==value,(prefix+key,value)
        assert f'DMA1_Channel{ch}, DMA_{direction}, DMA_PRIORITY_{priority}' in board
    for irq,priority in [('DMA1_Channel2',1),('DMA1_Channel3',1),('DMA1_Channel4',3),('EXTI0',2),('USART1',3)]:
        assert ioc[f'NVIC.{irq}_IRQn'].replace('\\:',':').startswith(f'true:{priority}:0:')
        assert f'HAL_NVIC_SetPriority({irq}_IRQn, {priority}, 0)' in board
    if reference:
        ref=Path(reference)
        sources='\n'.join(p.read_text(errors='replace') for p in
                          list((ref/'Core/Src').glob('*.c'))+list((ref/'Core/Inc').glob('*.h')))
        # F1 has fixed 16x UART oversampling, so CubeMX omits the assignment.
        # Archived CubeMX output predates the slow startup probe; it used /8.
        for token in (t for t in tokens if t not in ('UART_OVERSAMPLING_16','SPI_BAUDRATEPRESCALER_128')):
            assert token in sources,('CubeMX reference missing',token)
        for token in ['DMA1_Channel2','DMA1_Channel3','DMA1_Channel4','3000000','RCC_HSE_ON',
                      'GPIO_PIN_4','GPIO_PIN_0','GPIO_PIN_5','GPIO_PIN_6','GPIO_PIN_7']:
            assert token in sources,('CubeMX reference missing',token)
        for assignment in ['BaudRatePrescaler','CLKPolarity','CLKPhase','NSS','Direction',
                           'DataSize','BaudRate','WordLength','StopBits','Parity','HwFlowCtl','CRCPolynomial']:
            ours=set(re.findall(r'(?:hspi1|huart1)\.Init\.'+assignment+r'\s*=\s*([A-Za-z_0-9]+)',board))
            theirs=set(re.findall(r'(?:hspi1|huart1)\.Init\.'+assignment+r'\s*=\s*([A-Za-z_0-9]+)',sources))
            if assignment == 'BaudRatePrescaler':
                assert ours == {'SPI_BAUDRATEPRESCALER_128'}
                assert theirs == {'SPI_BAUDRATEPRESCALER_8'}
                continue
            if assignment == 'BaudRate':
                assert ours == {'APP_UART_BAUD'} and theirs == {'3000000'}
                continue
            assert ours==theirs,(assignment,ours,theirs)
        for instance,ch,priority,direction in [('spi1_rx',2,'VERY_HIGH','PERIPH_TO_MEMORY'),
                                              ('spi1_tx',3,'HIGH','MEMORY_TO_PERIPH'),
                                              ('usart1_tx',4,'MEDIUM','MEMORY_TO_PERIPH')]:
            assert f'hdma_{instance}.Instance = DMA1_Channel{ch}' in sources
            assert f'hdma_{instance}.Init.Priority = DMA_PRIORITY_{priority}' in sources
            assert f'hdma_{instance}.Init.Direction = DMA_{direction}' in sources
    print('PASS: critical IOC / HAL clock, pins, SPI, UART, DMA and IRQ settings'+
          ('; archived CubeMX reference matches except documented startup prescaler' if reference else ''))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference')
    check(parser.parse_args().reference)
